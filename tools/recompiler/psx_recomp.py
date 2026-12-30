"""Recompila o código de um jogo de PlayStation para C.

Uso:
    python tools/recompiler/psx_recomp.py games/mmx5/config/recomp.toml \
        --disc "roms/Mega Man X5 (USA).cue" [--mod tweaks="roms/....xdelta"] \
        --out games/mmx5/gen [--coverage arquivo ...]

O resultado (<prefixo>_gen_NN.c e <prefixo>_gen_table.c) é derivado do disco e
nunca vai para o repositório.

Como funciona:
  - Cada versão do disco tem um executável e, em alguns jogos, overlays:
    pedaços de código que o jogo carrega por cima uns dos outros. Uma versão
    modificada (--mod) pode ser um disco pronto ou um .xdelta do original.
  - As rotinas vêm da entrada, dos alvos de jal, dos ponteiros guardados nos
    dados e do que sobra entre uma rotina e outra; os casos de cada switch, da
    tabela lida antes do jr. Os endereços de --coverage (blocos vistos pelo
    interpretador) só conferem.
  - Cada rotina vira uma função C que entra pelo bloco em p->pc. Desvios dentro
    dela viram goto; chamadas, retornos e saltos por registrador põem o próximo
    endereço em p->pc e voltam ao laço de psx_run_frame.
  - Rotinas iguais em mais de uma versão ou overlay saem uma vez só. Cada uma
    leva o CRC-32 do que traduz, e backends/psx/psx_gen.c escolhe em tempo de
    execução a que bate com a RAM.
  - As regras de bloco, atraso de carga e ciclos são as de
    backends/psx/psx_cpu.c, para o estado ficar igual ao do interpretador.
"""
import argparse
import hashlib
import os
import struct
import sys
import tomllib
import zlib

import vcdiff

FORMAT = 2  # PSX_GEN_FORMAT (backends/psx/psx_gen.h)
S16 = lambda v: v - 0x10000 if v & 0x8000 else v

GTE_CYCLES = {0x01: 15, 0x06: 8, 0x0C: 6, 0x10: 8, 0x11: 8, 0x12: 8, 0x13: 19, 0x14: 13, 0x16: 44, 0x1B: 17,
              0x1C: 11, 0x1E: 14, 0x20: 30, 0x28: 5, 0x29: 8, 0x2A: 17, 0x2D: 5, 0x2E: 6, 0x30: 23, 0x3D: 5,
              0x3E: 5, 0x3F: 39}


def op_cycles(op):
    """Igual a psx_op_cycles (backends/psx/psx_cpu.c)."""
    code = op >> 26
    if 0x20 <= code <= 0x26 or code == 0x32:
        return 4
    if code == 0:
        fn = op & 63
        if fn in (0x18, 0x19):
            return 7
        if fn in (0x1A, 0x1B):
            return 36
    if code == 0x12 and op & (1 << 25):
        return GTE_CYCLES.get(op & 63, 1)
    return 1


class Disc:
    """Leitura de arquivos da imagem (setores crus de 2352 bytes)."""

    def __init__(self, path):
        if path.lower().endswith('.cue'):
            with open(path, encoding='utf-8', errors='replace') as f:
                name = f.read().split('"')[1]
            path = os.path.join(os.path.dirname(path), name)
        self.path, self.f = path, open(path, 'rb')

    def sector(self, lba):
        self.f.seek(lba * 2352 + 24)
        return self.f.read(2048)

    def read(self, lba, size):
        return b''.join(self.sector(lba + i) for i in range((size + 2047) // 2048))[:size]

    def find(self, name):
        return self.locate(name)[1]

    def locate(self, name):
        """(primeiro setor, conteúdo) de um arquivo da raiz."""
        pvd = self.sector(16)
        lba, size = struct.unpack_from('<I', pvd, 158)[0], struct.unpack_from('<I', pvd, 166)[0]
        d = self.read(lba, size)
        o = 0
        while o < size:
            n = d[o]
            if not n:
                o = (o // 2048 + 1) * 2048
                continue
            if d[o + 33:o + 33 + d[o + 32]].split(b';')[0].decode('ascii', 'replace') == name:
                at, n = struct.unpack_from('<I', d, o + 2)[0], struct.unpack_from('<I', d, o + 10)[0]
                return at, self.read(at, n)
            o += n
        raise SystemExit(f'{name}: não está no disco')


class Program:
    """Um trecho de código com endereço fixo: o executável ou um overlay."""

    def __init__(self, name, base, data, text=None, entry=None):
        self.name, self.base, self.entry = name, base, entry
        self.words = struct.unpack(f'<{len(data) // 4}I', data[:len(data) & ~3])
        self.start, self.end = base, base + 4 * len(self.words)
        self.text = text  # onde o código com certeza está; None: não se sabe
        self.tables = {}  # jr -> casos do switch
        self.pointers = {self.base + i * 4: v for i, v in enumerate(self.words) if self.has(v)}
        self.cases = self.find_tables(self.pointers)

    @classmethod
    def from_exe(cls, name, exe, text):
        if exe[:8] != b'PS-X EXE':
            raise SystemExit(f'{name}: não é um PS-X EXE')
        entry, _, base, size = struct.unpack_from('<4I', exe, 0x10)
        return cls(name, base, exe[0x800:0x800 + size], text, entry)

    def has(self, a):
        """a é um endereço daqui."""
        return self.start <= a < self.end and not a & 3

    def in_text(self, a):
        return self.text is not None and self.text[0] <= a < self.text[1] and not a & 3

    def find_tables(self, pointers):
        """Casa cada jr de switch com a sua tabela. O compilador faz de dois jeitos:
        lui at, alto; addu at, at, índice; lw r, baixo(at); nop; jr r
        lui b, alto; addiu b, b, baixo; addu i, i, b; lw r, 0(i); nop; jr r"""
        where = {}
        self.unresolved = []
        first, last = self.text or (self.start, self.end)
        for a in range(first, last, 4):
            op = self.op(a)
            reg = (op >> 21) & 31
            if op >> 26 or op & 63 != 8 or reg == 31 or op & 0x1FFFC0:
                continue
            parts = None  # registradores que somam a base da tabela -> o que falta somar
            for b in range(a - 4, max(first, a - 64) - 4, -4):
                q = self.op(b)
                code, rs, rt, rd = q >> 26, (q >> 21) & 31, (q >> 16) & 31, (q >> 11) & 31
                if parts is None:
                    if code == 0x23 and rt == reg:
                        parts = {rs: S16(q & 0xFFFF)}
                elif code == 0 and q & 63 == 0x21 and rd in parts:
                    low = parts.pop(rd)
                    parts[rs] = parts[rt] = low
                elif code == 9 and rt in parts and rs == rt:
                    parts[rt] += S16(q & 0xFFFF)
                elif code == 0x0F and rt in parts:
                    t = (((q & 0xFFFF) << 16) + parts[rt]) & 0xFFFFFFFF
                    if t in pointers:
                        where[a] = t
                        break
            if a not in where:
                self.unresolved.append(a)
        starts = set(where.values())
        for a, t in where.items():
            self.tables[a] = [pointers[p] for p in self._span(t, starts, pointers)]
        return {p for t in starts for p in self._span(t, starts, pointers)}

    @staticmethod
    def _span(t, starts, pointers):
        p = t
        while p in pointers and (p == t or p not in starts):
            yield p
            p += 4

    def op(self, a):
        return self.words[(a - self.base) >> 2]


def is_branch(op):
    code = op >> 26
    return 1 <= code <= 7 or (code == 0 and op & 63 in (0x08, 0x09))


def is_trap(op):
    return op >> 26 == 0 and op & 63 in (0x0C, 0x0D)


SPECIAL = {0x00, 0x02, 0x03, 0x04, 0x06, 0x07, 0x08, 0x09, 0x0C, 0x0D, 0x10, 0x11, 0x12, 0x13, 0x18, 0x19, 0x1A, 0x1B,
           0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x2A, 0x2B}
PLAIN = {0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x28, 0x29, 0x2A,
         0x2B, 0x2E, 0x32, 0x3A}


def valid(op):
    code = op >> 26
    if code == 0:
        return op & 63 in SPECIAL
    if code == 1:
        return (op >> 16) & 31 in (0, 1, 16, 17)
    if code <= 7:
        return True
    if code == 0x10:
        rs = (op >> 21) & 31
        return rs in (0, 4) or (rs == 16 and op & 63 == 0x10)
    if code == 0x12:
        return bool(op & (1 << 25)) or (op >> 21) & 31 in (0, 2, 4, 6)
    return code in PLAIN


def branch_target(a, op):
    code = op >> 26
    if code in (2, 3):
        return ((a + 4) & 0xF0000000) | (op & 0x3FFFFFF) << 2
    if code == 0:
        return None
    return (a + 4 + (S16(op & 0xFFFF) << 2)) & 0xFFFFFFFF


def reads(op):
    """Registradores lidos (sem o rt que lwl e lwr juntam com a carga)."""
    code, rs, rt = op >> 26, (op >> 21) & 31, (op >> 16) & 31
    if code == 0:
        fn = op & 63
        if fn in (0x00, 0x02, 0x03):
            return {rt}
        if fn in (0x08, 0x09, 0x11, 0x13):
            return {rs}
        if fn in (0x10, 0x12):
            return set()
        if fn in (0x0C, 0x0D):
            return set()
        return {rs, rt}
    if code in (2, 3, 0x0F):
        return set()
    if code in (4, 5):
        return {rs, rt}
    if code in (0x10, 0x12):
        return {rt} if rs in (4, 6) and not (code == 0x12 and op & (1 << 25)) else set()
    if code in (0x28, 0x29, 0x2A, 0x2B, 0x2E):
        return {rs, rt}
    return {rs}


def load_reg(op):
    """Registrador que recebe uma carga atrasada, ou 0."""
    code, rs, rt = op >> 26, (op >> 21) & 31, (op >> 16) & 31
    if 0x20 <= code <= 0x26:
        return rt
    if code == 0x10 and rs == 0:
        return rt
    if code == 0x12 and not op & (1 << 25) and rs in (0, 2):
        return rt
    return 0


class Function:
    """Blocos alcançáveis de uma entrada sem seguir chamadas."""

    def __init__(self, prog, entry, stop):
        self.entry = entry
        self.blocks = {}
        self.broken = False  # caiu em algo que não é código
        self.leaves = False  # tem por onde sair
        todo = [entry]
        seen = {entry}
        while todo:
            start = todo.pop()
            a, ops = start, []
            nexts = []
            while True:
                if not prog.has(a) or not prog.has(a + 4) or not valid(prog.op(a)):
                    ops = None
                    break
                op = prog.op(a)
                ops.append(a)
                if is_branch(op):
                    if not valid(prog.op(a + 4)) or is_branch(prog.op(a + 4)) or is_trap(prog.op(a + 4)):
                        ops = None
                        break
                    code, t = op >> 26, branch_target(a, op)
                    if code == 3 or (code == 0 and op & 63 == 9) or (code == 1 and (op >> 16) & 0x1E == 0x10):
                        nexts = [a + 8]
                    elif code == 0:
                        nexts = prog.tables.get(a, [])
                        self.leaves = True
                    elif code == 2:
                        nexts = [] if t in stop else [t]
                        self.leaves = self.leaves or t in stop or not prog.has(t)
                    elif op >> 16 == 0x1000:  # b: sempre
                        nexts = [t]
                    else:
                        nexts = [t, a + 8]
                    break
                if is_trap(op):
                    nexts = [a + 4]
                    break
                a += 4
                if a in seen or a in stop:  # cai num bloco conhecido
                    nexts = [a]
                    break
            if ops is None:
                self.broken = True
                continue
            self.blocks[start] = ops
            for n in nexts:
                if n not in seen and prog.has(n) and (n not in stop or n == entry):
                    seen.add(n)
                    todo.append(n)
        # Um alvo achado no meio de um bloco já lido o divide em dois.
        for start in sorted(self.blocks):
            ops = self.blocks[start]
            for i in range(1, len(ops)):
                if ops[i] in self.blocks:
                    self.blocks[start] = ops[:i]
                    break


class Emitter:
    def __init__(self, prog, fn):
        self.prog, self.fn = prog, fn
        self.words = set()  # tudo que o código gerado levou em conta

    # --- um bloco: registradores em variáveis locais, gravados no fim ---
    def reg(self, n):
        if n == 0:
            return '0u'
        if n not in self.cached:
            self.cached.add(n)
            self.loads.append(n)
        return f'r{n}'

    def put(self, n, expr):
        if n == 0:
            return
        if n not in self.cached:
            self.cached.add(n)
            self.fresh.add(n)
        self.dirty.add(n)
        self.code.append(f'r{n} = {expr};')

    def step(self, a, op, pend):
        """Traduz uma instrução comum. Devolve (registrador, expressão) se for
        uma carga atrasada."""
        code, rs, rt, rd, sh = op >> 26, (op >> 21) & 31, (op >> 16) & 31, (op >> 11) & 31, (op >> 6) & 31
        imm = op & 0xFFFF
        simm = f'0x{S16(imm) & 0xFFFFFFFF:X}u'
        r, put, code_out = self.reg, self.put, self.code
        if op == 0:
            return None
        if code == 0:
            fn = op & 63
            if fn in (0x10, 0x12):
                put(rd, 'p->hi' if fn == 0x10 else 'p->lo')
            elif fn in (0x11, 0x13):
                code_out.append(f'p->{"hi" if fn == 0x11 else "lo"} = {r(rs)};')
            elif fn in (0x18, 0x19, 0x1A, 0x1B):
                name = {0x18: 'mult', 0x19: 'multu', 0x1A: 'div', 0x1B: 'divu'}[fn]
                code_out.append(f'psx_{name}(p, {r(rs)}, {r(rt)});')
            elif rd == 0:
                return None
            else:
                s, t = (r(rs) if fn not in (0, 2, 3) else ''), r(rt)
                put(rd, {0x00: f'{t} << {sh}', 0x02: f'{t} >> {sh}', 0x03: f'(uint32_t)((int32_t){t} >> {sh})',
                         0x04: f'{t} << ({s} & 31)', 0x06: f'{t} >> ({s} & 31)',
                         0x07: f'(uint32_t)((int32_t){t} >> ({s} & 31))',
                         0x20: f'{s} + {t}', 0x21: f'{s} + {t}', 0x22: f'{s} - {t}', 0x23: f'{s} - {t}',
                         0x24: f'{s} & {t}', 0x25: f'{s} | {t}', 0x26: f'{s} ^ {t}', 0x27: f'~({s} | {t})',
                         0x2A: f'(int32_t){s} < (int32_t){t}', 0x2B: f'{s} < {t}'}[fn])
            return None
        if 8 <= code <= 0x0F:
            if rt == 0:
                return None
            if code == 0x0F:
                put(rt, f'0x{imm << 16:X}u')
                return None
            s = r(rs)
            put(rt, {8: f'{s} + {simm}', 9: f'{s} + {simm}', 10: f'(int32_t){s} < (int32_t){simm}',
                     11: f'{s} < {simm}', 12: f'{s} & 0x{imm:X}u', 13: f'{s} | 0x{imm:X}u',
                     14: f'{s} ^ 0x{imm:X}u'}[code])
            return None
        if code == 0x10:
            if rs == 0:
                return rt, f'psx_cop0_read(p, {rd})'
            if rs == 4:
                code_out.append(f'psx_cop0_write(p, {rd}, {r(rt)});')
            else:
                code_out.append('psx_cop0_rfe(p);')
            return None
        if code == 0x12:
            if op & (1 << 25):
                code_out.append(f'psx_gte_command(p, 0x{op:08X}u);')
            elif rs in (0, 2):
                return rt, f'psx_gte_read_{"data" if rs == 0 else "ctrl"}(p, {rd})'
            else:
                code_out.append(f'psx_gte_write_{"data" if rs == 4 else "ctrl"}(p, {rd}, {r(rt)});')
            return None
        addr = f'{r(rs)} + {simm}' if imm else r(rs)
        if code in (0x20, 0x21, 0x23, 0x24, 0x25):
            return rt, {0x20: f'(uint32_t)(int32_t)(int8_t)psx_rd8(p, {addr}, {pend})',
                        0x21: f'(uint32_t)(int32_t)(int16_t)psx_rd16(p, {addr}, {pend})',
                        0x23: f'psx_rd32(p, {addr}, {pend})', 0x24: f'psx_rd8(p, {addr}, {pend})',
                        0x25: f'psx_rd16(p, {addr}, {pend})'}[code]
        if code in (0x22, 0x26):
            cur = 'ld' if self.pending == rt and rt else r(rt)
            return rt, f'psx_lw{"l" if code == 0x22 else "r"}(p, {addr}, {cur}, {pend})'
        if code == 0x32:
            code_out.append(f'psx_gte_write_data(p, {rt}, psx_rd32(p, {addr}, {pend}));')
        elif code == 0x3A:
            code_out.append(f'psx_wr32(p, {addr}, psx_gte_read_data(p, {rt}), {pend});')
        else:
            name = {0x28: 'wr8', 0x29: 'wr16', 0x2A: 'swl', 0x2B: 'wr32', 0x2E: 'swr'}[code]
            code_out.append(f'psx_{name}(p, {addr}, {r(rt)}, {pend});')
        return None

    def commit(self):
        if self.pending:
            self.put(self.pending, 'ld')
            self.pending = 0

    def run(self, a, op, pend, nxt):
        """step com o atraso de carga: a carga só espera se a instrução
        seguinte lê o registrador."""
        old = self.pending
        res = self.step(a, op, pend)
        if res:
            reg, expr = res
            if old and old != reg:
                self.code.append(f'{{ uint32_t nv = {expr};')
                self.put(old, 'ld')
                self.code.append('ld = nv; }')
                self.pending = reg
            else:
                self.code.append(f'ld = {expr};')
                self.pending = reg
            self.uses_ld = True
            if not reg:
                self.pending = 0
            elif nxt is None or reg not in reads(nxt):
                self.commit()
        elif old:
            # A escrita desta instrução no mesmo registrador vale mais.
            if self.written(op) != old:
                self.put(old, 'ld')
            self.pending = 0

    @staticmethod
    def written(op):
        code = op >> 26
        if code == 0 and op & 63 not in (0x11, 0x13, 0x18, 0x19, 0x1A, 0x1B):
            return (op >> 11) & 31
        if 8 <= code <= 0x0F:
            return (op >> 16) & 31
        return 0

    def goto(self, t, indent='  '):
        """Fim de bloco com desvio para t."""
        if t in self.fn.blocks:
            return [f'{indent}if (p->cycles < p->next_event) goto L_{t:08X};', f'{indent}p->pc = 0x{t:08X}u;', f'{indent}return;']
        return [f'{indent}p->pc = 0x{t:08X}u;', f'{indent}return;']

    def extent(self, start):
        """Instruções do bloco. Se ele cai no seguinte com uma carga pendente, ou
        cai na entrada de outra rotina, segue até o desvio: o interpretador não
        para no meio."""
        prog, blocks = self.prog, self.fn.blocks
        ops = list(blocks[start])
        while True:
            op, n = prog.op(ops[-1]), ops[-1] + 4
            if is_branch(op) or is_trap(op):
                return ops
            if n in blocks and not (load_reg(op) and load_reg(op) in reads(prog.op(n))):
                return ops
            if not prog.has(n) or not valid(prog.op(n)):
                return None
            ops.append(n)

    def block(self, start):
        prog, ops = self.prog, self.extent(start)
        if ops is None:
            return None
        self.words.update(ops + [ops[-1] + 4])
        self.cached, self.loads, self.fresh, self.dirty = set(), [], set(), set()
        self.code, self.pending, self.uses_ld = [], 0, False
        tail, cyc = [], 0
        last = ops[-1]
        for i, a in enumerate(ops):
            op = prog.op(a)
            cyc += op_cycles(op)
            nxt = prog.op(a + 4) if a != last or not (is_branch(op) or is_trap(op)) else None
            if is_trap(op):
                self.commit()
                tail = [f'  p->pc = 0x{a + 4:08X}u;', f'  psx_{"syscall" if op & 63 == 0x0C else "break"}(p, 0x{a:08X}u);', '  return;']
                break
            if not is_branch(op):
                self.run(a, op, cyc, nxt)
                continue
            # Desvio: condição e alvo antes da carga pendente e da instrução de atraso.
            code, rs, rt, fn = op >> 26, (op >> 21) & 31, (op >> 16) & 31, op & 63
            t = branch_target(a, op)
            cond = link = None
            if code == 0:
                self.code.append(f'uint32_t to = {self.reg(rs)};')
                link = (op >> 11) & 31 if fn == 9 else None
            elif code == 1:
                cond = f'(int32_t){self.reg(rs)} {">=" if rt & 1 else "<"} 0'
                if rt & 0x1E == 0x10:
                    link = 31
            elif code == 3:
                link = 31
            elif code in (4, 5):
                if not (code == 4 and rs == rt):
                    cond = f'{self.reg(rs)} {"==" if code == 4 else "!="} {self.reg(rt)}'
            elif code in (6, 7):
                cond = f'(int32_t){self.reg(rs)} {"<=" if code == 6 else ">"} 0'
            if cond:
                self.code.append(f'bool taken = {cond};')
            self.commit()
            if link:
                self.put(link, f'0x{a + 8:08X}u')
            d = prog.op(a + 4)
            cyc += op_cycles(d)
            self.run(a + 4, d, cyc, None)
            self.commit()
            if code == 0:
                tail = ['  p->pc = to;', '  return;']
            elif cond:
                tail = ['  if (taken) {'] + self.goto(t, '    ') + ['  }'] + self.goto(a + 8)
            else:
                tail = self.goto(t)
            break
        else:
            # Cai no bloco seguinte, sem olhar o relógio (como o interpretador).
            tail = [f'  goto L_{last + 4:08X};']
        return self.finish(start, cyc, tail)

    def finish(self, start, cyc, tail):
        o = [f'L_{start:08X}: {{']
        both = sorted(self.cached)
        decl = [f'r{n} = p->r[{n}]' if n in self.loads else f'r{n}' for n in both]
        if self.uses_ld:
            decl.append('ld')
        if decl:
            o.append('  uint32_t ' + ', '.join(decl) + ';')
        o += ['  ' + c for c in self.code]
        o += [f'  p->r[{n}] = r{n};' for n in sorted(self.dirty)]
        o.append(f'  p->cycles += {cyc};')
        o += tail
        o.append('}')
        return o

    def function(self, name):
        good, body = [], []
        bodies = {s: self.block(s) for s in sorted(self.fn.blocks)}
        # Um bloco recusado sai, e quem dependia dele por goto também muda.
        while True:
            bad = [s for s, b in bodies.items() if b is None]
            if not bad:
                break
            for s in bad:
                del self.fn.blocks[s]
            bodies = {s: self.block(s) for s in sorted(self.fn.blocks)}
        for s, b in bodies.items():
            good.append(s)
            body += b
        if not good:
            return [], []
        o = [f'void {name}(Psx *p) {{', '  switch (p->pc) {']
        o += [f'    case 0x{s:08X}u: goto L_{s:08X};' for s in good]
        o += ['    default: psx_interp_block(p); return;', '  }']
        return good, o + body + ['}', '']


def spans(prog, words):
    """Os trechos de uma rotina: [(endereço, crc, palavras)]."""
    out = []
    for a in sorted(w for w in words if prog.has(w)):
        if out and a == out[-1][0] + 4 * out[-1][1]:
            out[-1][1] += 1
        else:
            out.append([a, 1])
    crc = lambda a, n: zlib.crc32(struct.pack(f'<{n}I', *(prog.op(a + 4 * i) for i in range(n))))
    return tuple((a, crc(a, n), n) for a, n in out)


# --- que rotinas há em cada trecho -----------------------------------------------


def jumps_of(prog, fn):
    """Alvos de jal, e de j para fora do trecho."""
    for ops in fn.blocks.values():
        for a in ops + [ops[-1] + 4]:
            op = prog.op(a) if prog.has(a) else 0
            if op >> 26 == 3 or (op >> 26 == 2 and not prog.has(branch_target(a, op))):
                yield branch_target(a, op)


def built_pointers(prog, fn):
    """Endereços montados com lui e addiu (ou ori): rotinas passadas adiante."""
    for ops in fn.blocks.values():
        high = {}
        for a in ops + [ops[-1] + 4]:
            op = prog.op(a) if prog.has(a) else 0
            code, rs, rt = op >> 26, (op >> 21) & 31, (op >> 16) & 31
            if code == 0x0F:
                high[rt] = (op & 0xFFFF) << 16
            elif code in (9, 0x0D) and rs in high:
                yield (high[rs] + (S16(op & 0xFFFF) if code == 9 else op & 0xFFFF)) & 0xFFFFFFFF


class Analysis:
    """As rotinas de um trecho. sure: endereços que com certeza são rotinas;
    maybe: os que só valem se o que há lá for mesmo código; jumped: os que são
    alvo de um salto direto, e por isso podem começar com um nop."""

    def __init__(self, prog, sure=(), maybe=(), exclude=(), jumped=()):
        self.prog, self.exclude = prog, exclude
        self.entries, self.used, self.gaps = set(), set(), 0
        self.outside = set()  # endereços de outros trechos citados aqui
        self.away = set()     # desses, os alvos de salto direto
        self.jumped = set(jumped)
        text = prog.text
        if text:
            self.outside.update(v for a, v in zip(range(prog.start, prog.end, 4), prog.words)
                                if not prog.in_text(a) and v >> 21 == 0x400 and not prog.has(v) and not v & 3)
        sure, maybe = set(sure), set(maybe)
        for a, v in prog.pointers.items():
            if a not in prog.cases:
                (sure if prog.in_text(v) and not prog.in_text(a) else maybe).add(v)
        if text:
            sure.add(prog.entry)
            for a in range(text[0], text[1], 4):
                if prog.op(a) >> 26 == 3:
                    sure.add(branch_target(a, prog.op(a)))
        for e in sorted(sure):
            self.explore(e, trusted=prog.in_text(e))
        for e in sorted(maybe):
            if e in self.jumped or self.after_end(e):
                self.explore(e)
        # Vãos: depois do fim de uma rotina começa outra (as que só são chamadas
        # por um ponteiro montado no código).
        first, last = text or (prog.start, max(self.used, default=prog.start))
        for a in range(first, last, 4):
            if a not in self.used and prog.op(a) and self.explore(a, trusted=text is not None):
                self.gaps += 1
        self.functions = {}
        for e in sorted(self.entries):
            fn = Function(prog, e, self.entries - {e})
            if fn.blocks:
                self.functions[e] = fn

    def after_end(self, a):
        """O que vem antes de a termina ali: um salto e a instrução de atraso, ou
        algo que não é código. Um ponteiro para o meio de uma rotina é de outro
        overlay, dos que dividem o mesmo endereço."""
        prog = self.prog
        b = a - 4
        while prog.has(b) and prog.op(b) == 0:
            b -= 4
        if not prog.has(b) or not prog.has(b - 4) or not valid(prog.op(b)):
            return True
        for c in (b, b - 4):  # o nop pulado pode ser o de atraso
            op = prog.op(c)
            if (op >> 26 == 0 and op & 63 == 8) or op >> 26 == 2 or op >> 16 == 0x1000 or not valid(op):
                return True
        return False

    def explore(self, entry, trusted=False):
        todo, found = [(entry, trusted)], False
        while todo:
            e, sure = todo.pop()
            if e in self.entries or e in self.exclude or not self.prog.has(e):
                continue
            fn = Function(self.prog, e, self.entries)
            blank = self.prog.op(e) == 0 and e not in self.jumped
            if not fn.blocks or (not sure and (fn.broken or not fn.leaves or blank)):
                continue
            found = True
            self.entries.add(e)
            for ops in fn.blocks.values():
                self.used.update(ops)
                self.used.add(ops[-1] + 4 if is_branch(self.prog.op(ops[-1])) else ops[-1])
            for t in jumps_of(self.prog, fn):
                if self.prog.has(t):
                    todo.append((t, self.prog.in_text(t)))
                else:
                    self.outside.add(t)
                    self.away.add(t)
            for t in built_pointers(self.prog, fn):
                if not self.prog.has(t):
                    self.outside.add(t)
                elif not self.prog.in_text(t):
                    todo.append((t, False))
        return found


# --- discos ------------------------------------------------------------------------


def overlays_of(cfg, exe, disc):
    """[(nome, endereço, dados)] de uma versão. A tabela dá o setor e o tamanho de
    cada overlay: no começo do próprio arquivo, com setores contados dele, ou
    dentro do executável, com setores do disco."""
    out = []
    for o in cfg.get('overlays', []):
        lba, data = disc.locate(o['file'])
        if 'table' in o:
            at, table, origin = int(o['table'], 16) - exe.base, struct.pack(f'<{len(exe.words)}I', *exe.words), lba
        else:
            at, table, origin = 0, data, 0
        for i in range(o['count']):
            sector, size = struct.unpack_from('<2I', table, at + i * 8)
            begin = (sector - origin) * 2048
            size = (size + 3) & ~3
            index = o.get('first', 0) + i
            for base in o['bases'][max(k for k in range(len(o['bases'])) if o['bases'][k][0] <= index)][1]:
                out.append((f'{index:02X}', int(base, 16), data[begin:begin + size]))
    return out


class Version:
    def __init__(self, cfg, disc, exclude):
        self.name = cfg.get('name', '')
        exe = disc.find(cfg['exe'])
        sha = hashlib.sha256(exe).hexdigest()
        if sha != cfg['exe_sha256']:
            if not cfg.get('mod'):
                raise SystemExit(f'{cfg["exe"]}: SHA-256 {sha}, esperado {cfg["exe_sha256"]}')
            print(f'{self.name}: {cfg["exe"]} é de outra versão do mod (SHA-256 {sha}); seguindo assim mesmo')
        text = [int(v, 16) for v in cfg['text']]
        self.exe = Program.from_exe(cfg['exe'], exe, text)
        overlays = [Program(n, base, data) for n, base, data in overlays_of(cfg, self.exe, disc)]
        main = Analysis(self.exe, exclude=exclude)
        parts = [Analysis(o, maybe=main.outside, exclude=exclude, jumped=main.away) for o in overlays]
        # Segunda volta: o que um overlay chama no executável (código que o mod
        # pôs no meio dos dados, ou a volta de um desvio dele para o meio de uma
        # rotina) e em overlays de outro lugar da memória.
        called = set().union(*(a.outside for a in parts)) if parts else set()
        if called:
            back = {t for t in called if self.exe.in_text(t)}
            main = Analysis(self.exe, sure=back, maybe=called - back, exclude=exclude,
                            jumped=set().union(*(a.away for a in parts)))
            again = []
            for o, a in zip(overlays, parts):
                refs = set().union(*(b.outside for b in parts if b.prog.start != o.start)) | main.outside
                more = {t for t in refs if o.has(t)} - a.entries
                again.append(Analysis(o, maybe=main.outside | more, exclude=exclude, jumped=main.away) if more else a)
            parts = again
        self.parts = [main] + parts


def parse_mod(text):
    name, _, path = text.partition('=')
    if not path:
        raise SystemExit(f'--mod {text}: use nome=arquivo')
    return name, path


def main():
    sys.stdout.reconfigure(encoding='utf-8')
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('config')
    ap.add_argument('--disc', required=True)
    ap.add_argument('--mod', action='append', default=[], help='nome=disco modificado ou .xdelta do original')
    ap.add_argument('--out', required=True)
    ap.add_argument('--coverage', nargs='*', default=[])
    args = ap.parse_args()
    with open(args.config, 'rb') as f:
        cfg = tomllib.load(f)['recomp']
    prefix = cfg['prefix']
    exclude = {int(h, 16) for h in cfg.get('exclude', [])}
    os.makedirs(args.out, exist_ok=True)
    mods = dict(parse_mod(m) for m in args.mod)
    versions = []
    for v in cfg.get('version', [cfg]):
        if not v.get('mod'):
            versions.append(Version(v, Disc(args.disc), exclude))
        elif v['name'] in mods:
            path = mods.pop(v['name'])
            if path.lower().endswith('.xdelta'):
                made = os.path.join(args.out, v['name'] + '.disc.tmp')
                try:
                    vcdiff.apply(Disc(args.disc).path, path, made)
                    disc = Disc(made)
                    versions.append(Version(v, disc, exclude))
                    disc.f.close()
                finally:
                    if os.path.exists(made):
                        os.remove(made)
            else:
                versions.append(Version(v, Disc(path), exclude))
        else:
            print(f'{v["name"]}: sem --mod {v["name"]}=arquivo, fica de fora')
    if mods:
        raise SystemExit(f'--mod: a configuração não tem {", ".join(mods)}')

    # Uma rotina por conteúdo: endereço, trechos e por onde se entra.
    made, order = {}, []
    for v in versions:
        count = 0
        for part in v.parts:
            for e, fn in part.functions.items():
                emitter = Emitter(part.prog, fn)
                good, text = emitter.function('@NAME@')
                if not good:
                    continue
                ranges = spans(part.prog, emitter.words)
                key = (e, ranges)
                if key not in made:
                    made[key] = [good, text, sum(len(fn.blocks[s]) for s in good)]
                    order.append(key)
                    count += 1
                elif len(good) > len(made[key][0]):
                    made[key][:2] = good, text
        main_part = v.parts[0]
        text = main_part.prog.text
        skipped = [a for a in range(text[0], text[1], 4) if a not in main_part.used and main_part.prog.op(a)]
        jrs = sorted({a for p in v.parts for a in p.prog.unresolved if a in p.used})
        show = lambda x: ' '.join(f'{i:08X}' for i in x[:12]) + (' ...' if len(x) > 12 else '')
        print(f'{v.name or "disco"}: {sum(len(p.functions) for p in v.parts)} rotinas em {len(v.parts)} trechos, {count} novas')
        print(f'  jr sem tabela: {len(jrs)} {show(jrs)}')
        print(f'  palavras do código do executável não traduzidas: {len(skipped)} {show(skipped)}')

    for old in os.listdir(args.out):
        if old.startswith(prefix + '_gen') and old.endswith('.c'):
            os.remove(os.path.join(args.out, old))
    order.sort(key=lambda k: (k[0], k[1]))
    total = sum(made[k][2] for k in order)
    nfiles = cfg.get('files', 16)
    names, taken = [], {}
    idx, size, lines = 0, 0, []

    def flush():
        nonlocal idx, size, lines
        if not lines:
            return
        head = ['/* Gerado por tools/recompiler/psx_recomp.py. Derivado do disco: não versionar. */', '#include "psx.h"', '']
        with open(os.path.join(args.out, f'{prefix}_gen_{idx:02d}.c'), 'w', encoding='utf-8', newline='\n') as f:
            f.write('\n'.join(head + lines))
        idx, size, lines = idx + 1, 0, []

    for key in order:
        good, text, n = made[key]
        k = taken[key[0]] = taken.get(key[0], -1) + 1
        name = f'{prefix}_f_{key[0]:08X}' + (f'_{k}' if k else '')
        names.append(name)
        lines += [f'void {name}(Psx *p);', text[0].replace('@NAME@', name)] + text[1:]
        size += n
        if size >= total / nfiles:
            flush()
    flush()

    with open(os.path.join(args.out, f'{prefix}_gen_table.c'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('/* Gerado por tools/recompiler/psx_recomp.py. Derivado do disco: não versionar. */\n#include "psx_gen.h"\n\n')
        f.write(f'#if PSX_GEN_FORMAT != {FORMAT}\n#error "código gerado de outra versão: rode tools/recompiler/psx_recomp.py de novo"\n#endif\n\n')
        f.writelines(f'void {n}(Psx *p);\n' for n in names)
        f.write(f'extern const PsxGenCode {prefix}_gen_code;\n\nstatic const PsxGenRange k_ranges[] = {{\n')
        f.writelines(f'    {{0x{a:08X}u, 0x{crc:08X}u, {n}}},\n' for key in order for a, crc, n in key[1])
        f.write('};\nstatic const uint32_t k_blocks[] = {\n')
        for key in order:
            f.write('    ' + ' '.join(f'0x{b:08X}u,' for b in made[key][0]) + '\n')
        f.write('};\nstatic const PsxGenFn k_fns[] = {\n')
        r = b = 0
        for name, key in zip(names, order):
            f.write(f'    {{{name}, {r}, {b}, {len(key[1])}, {len(made[key][0])}}},\n')
            r += len(key[1])
            b += len(made[key][0])
        f.write(f'}};\nconst PsxGenCode {prefix}_gen_code = {{k_ranges, k_blocks, k_fns, {len(order)}}};\n')
    print(f'{len(order)} rotinas, {total} instruções em {idx} arquivos')
    covered = set()
    for path in args.coverage:
        with open(path) as f:
            covered |= {int(line, 16) for line in f if line.strip()}
    if covered:
        have = {b for key in order for b in made[key][0]}
        missing = sorted(covered - have)
        print(f'cobertura: {len(covered)} blocos vistos, {len(missing)} sem código gerado ' + ' '.join(f'{x:08X}' for x in missing[:20]))


if __name__ == '__main__':
    main()

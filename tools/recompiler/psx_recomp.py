"""Recompila o executável de um jogo de PlayStation para C.

Uso:
    python tools/recompiler/psx_recomp.py games/mmx4/config/recomp.toml \
        --disc "roms/Mega Man X4 (USA).cue" --out games/mmx4/gen [--coverage arquivo ...]

O resultado (<prefixo>_gen_NN.c e <prefixo>_gen_table.c) é derivado do disco e
nunca vai para o repositório.

Como funciona:
  - O código fica no intervalo text da configuração. As rotinas vêm da entrada,
    dos alvos de jal, dos ponteiros guardados nos dados e do que sobra entre uma
    rotina e outra; os casos de cada switch, da tabela lida antes do jr. Os
    endereços de --coverage (blocos vistos pelo interpretador) só conferem.
  - Cada rotina vira uma função C que entra pelo bloco em p->pc. Desvios dentro
    dela viram goto; chamadas, retornos e saltos por registrador põem o próximo
    endereço em p->pc e voltam ao laço de psx_run_frame.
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

RAM = 0x80000000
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
        self.f = open(path, 'rb')

    def sector(self, lba):
        self.f.seek(lba * 2352 + 24)
        return self.f.read(2048)

    def read(self, lba, size):
        return b''.join(self.sector(lba + i) for i in range((size + 2047) // 2048))[:size]

    def find(self, name):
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
                return self.read(struct.unpack_from('<I', d, o + 2)[0], struct.unpack_from('<I', d, o + 10)[0])
            o += n
        raise SystemExit(f'{name}: não está no disco')


class Program:
    def __init__(self, exe, text):
        if exe[:8] != b'PS-X EXE':
            raise SystemExit('não é um PS-X EXE')
        self.entry, _, self.base, self.size = struct.unpack_from('<4I', exe, 0x10)
        self.words = struct.unpack_from(f'<{self.size // 4}I', exe, 0x800)
        self.start, self.end = text
        self.tables = {}  # jr -> casos do switch

    def has(self, a):
        """a é um endereço de código."""
        return self.start <= a < self.end and not a & 3

    def data_pointers(self):
        """Ponteiros para o código guardados fora dele: {onde: alvo}."""
        out = {}
        for i, v in enumerate(self.words):
            a = self.base + i * 4
            if not self.start <= a < self.end and self.has(v):
                out[a] = v
        return out

    def find_tables(self, pointers):
        """Casa cada jr de switch com a sua tabela:
        lui at, alto; addu at, at, índice; lw r, baixo(at); nop; jr r"""
        where = {}
        self.unresolved = []
        for a in range(self.start, self.end, 4):
            op = self.op(a)
            reg = (op >> 21) & 31
            if op >> 26 or op & 63 != 8 or reg == 31:
                continue
            low = base = None
            for b in range(a - 4, max(self.start, a - 64) - 4, -4):
                q = self.op(b)
                if low is None:
                    if q >> 26 == 0x23 and (q >> 16) & 31 == reg:
                        low, base = S16(q & 0xFFFF), (q >> 21) & 31
                elif q >> 26 == 0x0F and (q >> 16) & 31 == base:
                    where[a] = (((q & 0xFFFF) << 16) + low) & 0xFFFFFFFF
                    break
            if a not in where or where[a] not in pointers:
                where.pop(a, None)
                self.unresolved.append(a)
        starts = set(where.values())
        for a, t in where.items():
            cases, p = [], t
            while p in pointers and (p == t or p not in starts):
                cases.append(pointers[p])
                p += 4
            self.tables[a] = cases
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
                    elif code == 2:
                        nexts = [] if t in stop else [t]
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

    def function(self):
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
        o = [f'static void f_{self.fn.entry:08X}(Psx *p) {{', '  switch (p->pc) {']
        o += [f'    case 0x{s:08X}u: goto L_{s:08X};' for s in good]
        o += ['    default: psx_interp_block(p); return;', '  }']
        return good, o + body + ['}', '']


def spans(prog, words):
    """Os trechos de uma rotina, com o CRC-32: (endereço, crc, palavras, se a
    rotina continua no próximo). É como o programa sabe, num disco com patch,
    quais rotinas ainda valem."""
    out = []
    for a in sorted(w for w in words if prog.has(w)):
        if out and a == out[-1][0] + 4 * out[-1][1]:
            out[-1][1] += 1
        else:
            out.append([a, 1])
    crc = lambda a, n: zlib.crc32(struct.pack(f'<{n}I', *(prog.op(a + 4 * i) for i in range(n))))
    return [(a, crc(a, n), n, int(i + 1 < len(out))) for i, (a, n) in enumerate(out)]


def main():
    sys.stdout.reconfigure(encoding='utf-8')
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('config')
    ap.add_argument('--disc', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--coverage', nargs='*', default=[])
    args = ap.parse_args()
    with open(args.config, 'rb') as f:
        cfg = tomllib.load(f)['recomp']
    prefix = cfg['prefix']
    exe = Disc(args.disc).find(cfg['exe'])
    sha = hashlib.sha256(exe).hexdigest()
    if sha != cfg['exe_sha256']:
        raise SystemExit(f'{cfg["exe"]}: SHA-256 {sha}, esperado {cfg["exe_sha256"]}')
    prog = Program(exe, [int(v, 16) for v in cfg['text']])
    exclude = {int(h, 16) for h in cfg.get('exclude', [])}
    covered = set()
    for path in args.coverage:
        with open(path) as f:
            covered |= {int(line, 16) for line in f if line.strip()}
    covered = {a for a in covered if prog.has(a)}

    pointers = prog.data_pointers()
    cases = prog.find_tables(pointers)
    entries = {prog.entry} | {v for a, v in pointers.items() if a not in cases}
    for a in range(prog.start, prog.end, 4):
        if prog.op(a) >> 26 == 3 and prog.has(branch_target(a, prog.op(a))):
            entries.add(branch_target(a, prog.op(a)))
    owner, functions = {}, {}

    def add(entry):
        if entry in functions or entry in exclude or not prog.has(entry):
            return
        fn = Function(prog, entry, entries - {entry})
        if fn.blocks:
            functions[entry] = fn
            for s in fn.blocks:
                owner.setdefault(s, entry)

    for e in sorted(entries):
        add(e)
    # Vãos: depois do fim de uma rotina começa outra (as que só são chamadas
    # por um ponteiro montado no código).
    used = set()

    def mark(fn):
        for ops in fn.blocks.values():
            used.update(ops)
            used.add(ops[-1] + 4 if is_branch(prog.op(ops[-1])) else ops[-1])

    for fn in functions.values():
        mark(fn)
    gaps = []
    for a in range(prog.start, prog.end, 4):
        if a in used or prog.op(a) == 0:
            continue
        add(a)
        if a in functions:
            entries.add(a)
            mark(functions[a])
            gaps.append(a)
    skipped = [a for a in range(prog.start, prog.end, 4) if a not in used and prog.op(a)]
    late = 0
    for c in sorted(covered):
        if c not in owner:
            entries.add(c)
            add(c)
            late += 1

    os.makedirs(args.out, exist_ok=True)
    for old in os.listdir(args.out):
        if old.startswith(prefix + '_gen') and old.endswith('.c'):
            os.remove(os.path.join(args.out, old))
    nfiles = cfg.get('files', 16)
    order = sorted(functions)
    total = sum(sum(len(o) for o in functions[e].blocks.values()) for e in order)
    table, size, idx, instrs = {}, 0, 0, 0
    lines, names, ranges = [], [], []

    def flush():
        nonlocal lines, idx, size
        if not lines:
            return
        path = os.path.join(args.out, f'{prefix}_gen_{idx:02d}.c')
        head = ['/* Gerado por tools/recompiler/psx_recomp.py. Derivado do disco: não versionar. */', '#include "psx.h"', '']
        head += [f'void {prefix}_gen_part_{idx:02d}(PsxBlockFn *t);', '']
        reg = [f'void {prefix}_gen_part_{idx:02d}(PsxBlockFn *t) {{']
        reg += [f'  t[0x{(s & 0x1FFFFF) >> 2:X}] = f_{e:08X};' for s, e in names]
        with open(path, 'w', encoding='utf-8', newline='\n') as f:
            f.write('\n'.join(head + lines + reg + ['}', '']))
        lines, size = [], 0
        names.clear()
        idx += 1

    blocks = 0
    for e in order:
        fn = functions[e]
        emitter = Emitter(prog, fn)
        good, text = emitter.function()
        mine = [s for s in good if s not in table]
        if not mine:
            continue
        for s in mine:
            table[s] = e
            names.append((s, e))
        ranges += spans(prog, emitter.words)
        lines += text
        n = sum(len(fn.blocks[s]) for s in good)
        size += n
        instrs += n
        blocks += len(good)
        if size >= total / nfiles:
            flush()
    flush()
    with open(os.path.join(args.out, f'{prefix}_gen_table.c'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('/* Gerado por tools/recompiler/psx_recomp.py. Derivado do disco: não versionar. */\n#include "psx_gen.h"\n\n')
        for i in range(idx):
            f.write(f'void {prefix}_gen_part_{i:02d}(PsxBlockFn *t);\n')
        f.write(f'void {prefix}_gen_register(PsxBlockFn *t);\nextern const PsxGenCode {prefix}_gen_code;\n\n')
        f.write('static const PsxGenRange k_ranges[] = {\n')
        f.writelines(f'    {{0x{a:08X}u, 0x{crc:08X}u, {n}, {more}}},\n' for a, crc, n, more in ranges)
        f.write(f'}};\nconst PsxGenCode {prefix}_gen_code = {{k_ranges, {len(ranges)}}};\n\n')
        f.write(f'void {prefix}_gen_register(PsxBlockFn *t) {{\n')
        for i in range(idx):
            f.write(f'  {prefix}_gen_part_{i:02d}(t);\n')
        f.write('}\n')
    missing = [c for c in covered if c not in table]
    print(f'{len(order)} rotinas ({len(gaps)} achadas nos vãos, {late} só pela cobertura), {blocks} blocos, '
          f'{instrs} instruções em {idx} arquivos; {len(prog.tables)} switches')
    show = lambda v: ' '.join(f'{x:08X}' for x in v[:12]) + (' ...' if len(v) > 12 else '')
    print(f'jr sem tabela: {len(prog.unresolved)} {show(prog.unresolved)}')
    print(f'palavras do código não traduzidas: {len(skipped)} {show(skipped)}')
    if covered:
        print(f'cobertura: {len(covered)} blocos vistos, {len(missing)} sem código gerado {show(sorted(missing))}')


if __name__ == '__main__':
    main()

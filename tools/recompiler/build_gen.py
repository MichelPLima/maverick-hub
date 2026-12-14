#!/usr/bin/env python3
"""
build_gen.py: gera o C recompilado de um jogo a partir de um log de profile.

  python tools/recompiler/build_gen.py <rom> <profile.log> <pasta gen>
         [--prefix mmx1] [--config games/mmx1/config/recomp.toml]

1. Lê as linhas "PROF BBAAAA count P JSR|JSL [flags]" que o executável do jogo
   imprime com --profile N (recomp_timed_profile_dump). Rotinas marcadas
   MULTI-MX (chamadas com larguras de M/X diferentes) ficam de fora.
2. Escreve <gen>/routines.txt no formato do autogen.py ("BBAAAA P JSR|JSL").
   Se o arquivo já existir, as rotinas novas são somadas às antigas, para que
   vários profiles (boot, fases diferentes) se acumulem.
   Ficam de fora as rotinas de [recomp.exclude] do config e as que alcançam,
   direta ou indiretamente, um endereço de [recomp].yield (rotinas que trocam
   de pilha não podem virar funções C comuns). O motivo de cada exclusão vai
   para <gen>/excluded.txt.
   Com --validated LOG..., só entram as rotinas que passaram na validação
   lockstep (linhas VALIDATE do mmx1 --recomp validate): chamadas > 0,
   nenhuma falha de memória ou registrador e nenhuma chamada pulada. Rode a
   validação com SNESRECOMP_VALIDATE_MAX alto: o padrão (300) só confere as
   primeiras chamadas de cada rotina. É a lista segura para o modo on.
3. Roda third_party/snesrecomp/tools/autogen.py e gera <gen>/<prefix>_gen.c.
4. Acrescenta ao .c uma tabela com as rotinas geradas e o tipo de chamada,
   usada para interceptar ou validar cada uma no modo timed:
     const GenRoutine gen_routines[]; const int gen_routine_count;

Tudo em <gen> é derivado da ROM e não pode ir para o git.
"""
import argparse
import os
import re
import subprocess
import sys
import tomllib

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SNESRECOMP_TOOLS = os.path.join(REPO, "third_party", "snesrecomp", "tools")
AUTOGEN = os.path.join(SNESRECOMP_TOOLS, "autogen.py")

sys.path.insert(0, SNESRECOMP_TOOLS)
from callgraph import insn_len, resolve_table  # noqa: E402
from disasm65816 import OPCODES, detect_mapping, rom_read  # noqa: E402

PROF_RE = re.compile(r"^PROF\s+([0-9A-Fa-f]{6})\s+\d+\s+([0-9A-Fa-f]{2})\s+(JSR|JSL)\b(.*)$")
LIST_RE = re.compile(r"^([0-9A-Fa-f]{6})\s+([0-9A-Fa-f]{2})\s+(JSR|JSL)\s*$")
REGISTER_RE = re.compile(r"func_table_register\(0x([0-9A-Fa-f]{6}),")
VALIDATE_RE = re.compile(
    r"^VALIDATE ([0-9A-Fa-f]{6}) calls=(\d+) mem_fail=(\d+) reg_fail=(\d+) mx_fail=\d+ skipped=(\d+)")


def read_validation(paths):
    """{addr: (calls, falhas)} somando todos os relatórios. Uma chamada pulada
    (a rotina caiu no interpretador no meio) conta como falha: não foi conferida."""
    result = {}
    for path in paths:
        with open(path, encoding="utf-8", errors="replace") as f:
            for line in f:
                m = VALIDATE_RE.match(line.strip())
                if m:
                    addr = int(m.group(1), 16)
                    calls, fails = result.get(addr, (0, 0))
                    result[addr] = (calls + int(m.group(2)),
                                    fails + int(m.group(3)) + int(m.group(4)) + int(m.group(5)))
    return result


def read_profile(path):
    routines, multi = {}, set()
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            m = PROF_RE.match(line.strip())
            if not m:
                continue
            addr = int(m.group(1), 16)
            if "MULTI-MX" in m.group(4):
                multi.add(addr)
                continue
            routines[addr] = (int(m.group(2), 16) & 0x30, m.group(3))
    return routines, multi


def read_list(path):
    routines = {}
    if not os.path.exists(path):
        return routines
    with open(path, encoding="utf-8") as f:
        for line in f:
            m = LIST_RE.match(line.split("#")[0].strip())
            if m:
                routines[int(m.group(1), 16)] = (int(m.group(2), 16), m.group(3))
    return routines


def write_list(path, routines):
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("# Rotinas para o autogen.py: BBAAAA P JSR|JSL. Gerado por build_gen.py.\n")
        for addr in sorted(routines):
            p, kind = routines[addr]
            f.write(f"{addr:06X} {p:02X} {kind}\n")


# --------------------------------------------------------------------------
# Alcance: quais rotinas uma rotina pode chamar (direta ou indiretamente)
# --------------------------------------------------------------------------

def _rd16(data, pb, pc):
    return rom_read(data, pb, pc) | (rom_read(data, pb, (pc + 1) & 0xFFFF) << 8)


def _norm(addr):
    """Bancos $00-$3F espelham $80-$BF no LoROM: compara sempre pela forma $8x."""
    return addr | 0x800000 if (addr >> 16) < 0x40 else addr


def direct_callees(data, entry, m8, x8):
    """Alvos de JSR/JSL/JML e de jump tables alcançáveis a partir de entry,
    seguindo desvios dentro da rotina. Devolve {alvo: (m8, x8)}."""
    callees = {}
    visited = set()
    work = [((entry >> 16) & 0xFF, entry & 0xFFFF, m8, x8)]
    while work:
        pb, pc, m8, x8 = work.pop()
        while True:
            key = (pb << 16) | pc
            if key in visited or len(visited) > 20000:
                break
            visited.add(key)
            op = rom_read(data, pb, pc)
            if op not in OPCODES:
                break
            name, extra, mode = OPCODES[op]
            nxt = (pc + insn_len(name, extra, mode, m8, x8)) & 0xFFFF
            imm = rom_read(data, pb, (pc + 1) & 0xFFFF)
            if op == 0xC2:
                m8 = m8 and not imm & 0x20
                x8 = x8 and not imm & 0x10
            elif op == 0xE2:
                m8 = m8 or bool(imm & 0x20)
                x8 = x8 or bool(imm & 0x10)
            elif op == 0x20:
                callees[(pb << 16) | _rd16(data, pb, (pc + 1) & 0xFFFF)] = (m8, x8)
            elif op in (0x22, 0x5C):
                t = _rd16(data, pb, (pc + 1) & 0xFFFF) | (rom_read(data, pb, (pc + 3) & 0xFFFF) << 16)
                callees[t] = (m8, x8)
                if op == 0x5C:
                    break
            elif op in (0xFC, 0x7C):
                for h in resolve_table(data, pb, _rd16(data, pb, (pc + 1) & 0xFFFF)):
                    callees[(pb << 16) | h] = (m8, x8)
                if op == 0x7C:
                    break
            elif op == 0x4C:
                work.append((pb, _rd16(data, pb, (pc + 1) & 0xFFFF), m8, x8))
                break
            elif op in (0x60, 0x6B, 0x40, 0xDB, 0x6C, 0xDC):
                break
            elif op in (0x80, 0x82):
                if op == 0x80:
                    rel = imm - 0x100 if imm >= 0x80 else imm
                    work.append((pb, (pc + 2 + rel) & 0xFFFF, m8, x8))
                else:
                    rel = _rd16(data, pb, (pc + 1) & 0xFFFF)
                    rel = rel - 0x10000 if rel >= 0x8000 else rel
                    work.append((pb, (pc + 3 + rel) & 0xFFFF, m8, x8))
                break
            elif op in (0x10, 0x30, 0x50, 0x70, 0x90, 0xB0, 0xD0, 0xF0):
                rel = imm - 0x100 if imm >= 0x80 else imm
                work.append((pb, (pc + 2 + rel) & 0xFFFF, m8, x8))
            pc = nxt
    return callees


def find_yield_paths(data, routines, yields):
    """Para cada rotina, o caminho de chamadas até um yield, ou None."""
    memo = {_norm(a): [_norm(a)] for a in yields}
    in_progress = set()

    def path_from(addr, m8, x8):
        addr = _norm(addr)
        if addr in memo:
            return memo[addr]
        if addr in in_progress:
            return None  # recursão: o ciclo é resolvido por quem entrou primeiro
        in_progress.add(addr)
        found = None
        for callee, (cm8, cx8) in direct_callees(data, addr, m8, x8).items():
            sub = path_from(callee, cm8, cx8)
            if sub:
                found = [addr] + sub
                break
        in_progress.discard(addr)
        memo[addr] = found
        return found

    return {a: path_from(a, bool(p & 0x20), bool(p & 0x10)) for a, (p, _) in routines.items()}


def load_config(path):
    if not path:
        return set(), {}
    with open(path, "rb") as f:
        cfg = tomllib.load(f).get("recomp", {})
    yields = {int(a, 16) for a in cfg.get("yield", [])}
    exclude = {int(a, 16): why for a, why in cfg.get("exclude", {}).items()}
    return yields, exclude


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("rom")
    ap.add_argument("profile")
    ap.add_argument("gen_dir")
    ap.add_argument("--prefix", default="game")
    ap.add_argument("--config", help="recomp.toml com [recomp].yield e [recomp.exclude]")
    ap.add_argument("--validated", nargs="+", metavar="LOG",
                    help="relatórios do --recomp validate; só gera as rotinas aprovadas")
    args = ap.parse_args()
    for stream in (sys.stdout, sys.stderr):
        stream.reconfigure(encoding="utf-8")  # pipes no Windows usam cp1252
    yields, manual_exclude = load_config(args.config)

    os.makedirs(args.gen_dir, exist_ok=True)
    list_path = os.path.join(args.gen_dir, "routines.txt")
    out_c = os.path.join(args.gen_dir, f"{args.prefix}_gen.c")

    routines = read_list(list_path)
    before = len(routines)
    new, multi = read_profile(args.profile)
    routines.update(new)
    for addr in multi:
        routines.pop(addr, None)
    write_list(list_path, routines)
    print(f"build_gen: {len(new)} rotinas no profile, {len(multi)} MULTI-MX ignoradas, "
          f"lista com {len(routines)} (antes {before})")

    # Exclusões: manuais e as que alcançam um yield.
    with open(args.rom, "rb") as f:
        data = f.read()
    if len(data) % 1024 == 512:
        data = data[512:]
    detect_mapping(data)
    excluded = {a: why for a, why in manual_exclude.items() if a in routines}
    if yields:
        for addr, path in find_yield_paths(data, routines, yields).items():
            if path and addr not in excluded:
                excluded[addr] = "alcança yield: " + " -> ".join(f"${a:06X}" for a in path)
    if args.validated:
        report = read_validation(args.validated)
        for addr in routines:
            if addr in excluded:
                continue
            calls, fails = report.get(addr, (0, 0))
            if fails:
                excluded[addr] = f"falhou ou foi pulada na validação ({fails} ocorrências, {calls} conferidas)"
            elif calls == 0:
                excluded[addr] = "não validada (pulada ou não chamada)"
    with open(os.path.join(args.gen_dir, "excluded.txt"), "w", encoding="utf-8", newline="\n") as f:
        for addr in sorted(excluded):
            f.write(f"{addr:06X} {excluded[addr]}\n")
    to_lift = {a: v for a, v in routines.items() if a not in excluded}
    lift_list = os.path.join(args.gen_dir, "routines_lift.txt")
    write_list(lift_list, to_lift)
    print(f"build_gen: {len(excluded)} excluídas (ver excluded.txt), {len(to_lift)} vão para o autogen")

    result = subprocess.run([sys.executable, "-I", AUTOGEN, args.rom, lift_list, out_c],
                            capture_output=True, text=True)
    sys.stdout.write(result.stdout)
    sys.stderr.write(result.stderr)
    if result.returncode != 0:
        return result.returncode

    with open(out_c, encoding="utf-8") as f:
        text = f.read()
    lifted = [int(a, 16) for a in REGISTER_RE.findall(text)]
    table = ["", "/* Tabela acrescentada por tools/recompiler/build_gen.py. */",
             "typedef struct GenRoutine { unsigned addr; int is_long; } GenRoutine;",
             "const GenRoutine gen_routines[] = {"]
    for addr in lifted:
        table.append(f"    {{0x{addr:06X}, {1 if routines[addr][1] == 'JSL' else 0}}},")
    if not lifted:
        table.append("    {0, 0},")
    table.append("};")
    table.append(f"const int gen_routine_count = {len(lifted)};")
    with open(out_c, "a", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(table) + "\n")
    print(f"build_gen: tabela com {len(lifted)} rotinas acrescentada a {out_c}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

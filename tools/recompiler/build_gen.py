#!/usr/bin/env python3
"""
build_gen.py: gera o C recompilado de um jogo a partir de um log de profile.

  python tools/recompiler/build_gen.py <rom> <profile.log> <pasta gen>
         [--prefix mmx1] [--config games/mmx1/config/recomp.toml] [--fibers]
         [--validated LOG...]

1. Lê as linhas "PROF BBAAAA count P JSR|JSL [flags]" que o executável do jogo
   imprime com --profile N (recomp_timed_profile_dump). Rotinas marcadas
   MULTI-MX (chamadas com larguras de M/X diferentes) ficam de fora.
2. Escreve <gen>/routines.txt no formato do autogen.py ("BBAAAA P JSR|JSL").
   Se o arquivo já existir, as rotinas novas são somadas às antigas, para que
   vários profiles (boot, fases diferentes) se acumulem. O profile pode ser a
   concatenação de vários logs. Uma rotina vista com larguras de M/X (ou tipo
   de chamada) diferentes em logs diferentes, ou diferente da lista acumulada,
   também conta como MULTI-MX. As MULTI-MX ficam em <gen>/multi_mx.txt e não
   voltam à lista em profiles seguintes. Os endereços do config usam a mesma
   forma de banco que o jogo usa ($80-$BF no X1, $00-$3F no X2). Código que o
   jogo copia para a WRAM só entra se o bloco estiver em [recomp.wram].
   Ficam de fora as rotinas de [recomp.exclude] do config e as que alcançam,
   direta ou indiretamente, um endereço de [recomp].avoid. Os pontos de troca
   de tarefa ([recomp.tasks] yield e exit) nunca são gerados. Sem --fibers, as
   rotinas que alcançam um deles também ficam de fora (rotinas que trocam de
   pilha não podem virar funções C comuns). Com --fibers, elas entram marcadas
   como "precisa de fiber": o executável só as usa com o backend de tarefas
   (backends/snes/task_fibers). O motivo de cada exclusão vai para
   <gen>/excluded.txt.
   Com --validated LOG..., só entram as rotinas que passaram na validação
   lockstep (linhas VALIDATE do mmx1 --recomp validate): chamadas > 0,
   nenhuma falha de memória ou registrador e nenhuma chamada pulada. Rode a
   validação com SNESRECOMP_VALIDATE_MAX alto: o padrão (300) só confere as
   primeiras chamadas de cada rotina. É a lista segura para o modo on.
3. Roda o autogen.py do snesrecomp (por tools/recompiler/autogen_ext.py, que
   transforma JMP para um ponto de troca de tarefa em chamada de cauda) e gera
   <gen>/<prefix>_gen.c.
4. Acrescenta ao .c uma tabela com as rotinas geradas, o tipo de chamada e se
   precisam de fiber, as larguras de M/X com que o código foi gerado, mais os
   endereços de [recomp.tasks]. Antes, troca as chamadas do código gerado
   (func_table_call_jsr/func_table_call) por snes_call_jsr/snes_call_jsl de
   backends/snes/snes_call.h, cujo fallback para o interpretador não empilha
   retorno sentinela:
     const GenRoutine <prefix>_gen_routines[]; const int <prefix>_gen_routine_count;
     const GenTasks <prefix>_gen_tasks;
   Todos os símbolos levam o prefixo do jogo (<prefix>_gen_808000), para o
   código gerado de vários jogos caber no mesmo executável.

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
AUTOGEN_EXT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "autogen_ext.py")
# Versão do formato da tabela acrescentada ao .c; o executável confere.
GEN_TABLE_VERSION = 5

sys.path.insert(0, SNESRECOMP_TOOLS)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import autogen_ext  # noqa: E402
import callgraph  # noqa: E402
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
            if not autogen_ext.has_code(addr):
                continue  # código na WRAM fora de [recomp.wram]: roda sempre o original
            if "MULTI-MX" in m.group(4):
                multi.add(addr)
                continue
            entry = (int(m.group(2), 16) & 0x30, m.group(3))
            if routines.get(addr, entry) != entry:
                multi.add(addr)  # larguras diferentes em logs diferentes
            routines[addr] = entry
    for addr in multi:
        routines.pop(addr, None)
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


def direct_callees(data, entry, m8, x8, stops=frozenset(), exit_widths=None):
    """Alvos de JSR/JSL/JML e de jump tables alcançáveis a partir de entry,
    seguindo desvios dentro da rotina. Um JMP abs para um endereço de `stops`
    conta como chamada (não é seguido). Com exit_widths (de autogen_ext), o
    caminho continua depois de JSR/JSL com o M/X em que o alvo volta.
    Devolve {alvo: (m8, x8)}."""
    callees = {}
    visited = set()
    work = [((entry >> 16) & 0xFF, entry & 0xFFFF, m8, x8)]
    while work:
        pb, pc, m8, x8 = work.pop()
        while True:
            key = ((pb << 16) | pc, m8, x8)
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
            elif op in (0x20, 0x22):
                if op == 0x20:
                    t = (pb << 16) | _rd16(data, pb, (pc + 1) & 0xFFFF)
                else:
                    t = _rd16(data, pb, (pc + 1) & 0xFFFF) | (rom_read(data, pb, (pc + 3) & 0xFFFF) << 16)
                callees[t] = (m8, x8)
                widths = exit_widths(t, m8, x8) if exit_widths and _norm(t) not in stops else None
                # Superaproximação: segue também a largura de antes da chamada,
                # para não perder um caminho até um ponto de troca.
                for wm, wx in sorted(widths or ()):
                    if (wm, wx) != (m8, x8):
                        work.append((pb, nxt, wm, wx))
            elif op == 0x5C:
                t = _rd16(data, pb, (pc + 1) & 0xFFFF) | (rom_read(data, pb, (pc + 3) & 0xFFFF) << 16)
                callees[t] = (m8, x8)
                break
            elif op in (0xFC, 0x7C):
                for h in resolve_table(data, pb, _rd16(data, pb, (pc + 1) & 0xFFFF)):
                    callees[(pb << 16) | h] = (m8, x8)
                if op == 0x7C:
                    break
            elif op == 0x4C:
                t = (pb << 16) | _rd16(data, pb, (pc + 1) & 0xFFFF)
                if _norm(t) in stops:
                    callees[t] = (m8, x8)
                else:
                    work.append((pb, t & 0xFFFF, m8, x8))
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


def find_paths(data, routines, targets, exit_widths=None):
    """Para cada rotina, o caminho de chamadas até um endereço de targets, ou None."""
    targets = frozenset(_norm(a) for a in targets)
    memo = {a: [a] for a in targets}
    in_progress = set()
    has_code = autogen_ext.has_code

    def path_from(addr, m8, x8):
        addr = _norm(addr)
        if addr in memo:
            return memo[addr]
        if addr in in_progress or not has_code(addr):
            return None  # recursão: o ciclo é resolvido por quem entrou primeiro
        in_progress.add(addr)
        found = None
        for callee, (cm8, cx8) in direct_callees(data, addr, m8, x8, targets, exit_widths).items():
            sub = path_from(callee, cm8, cx8)
            if sub:
                found = [addr] + sub
                break
        in_progress.discard(addr)
        memo[addr] = found
        return found

    return {a: path_from(a, bool(p & 0x20), bool(p & 0x10)) for a, (p, _) in routines.items()}


def load_config(path):
    """Devolve (avoid, exclude, tasks). tasks: dict com yield, exit (conjuntos),
    task_id e task_start (inteiros ou None). Os blocos de [recomp.wram] já
    ficam instalados."""
    tasks = {"yield": set(), "exit": set(), "task_id": None, "task_start": None}
    if not path:
        return set(), {}, tasks
    with open(path, "rb") as f:
        cfg = tomllib.load(f).get("recomp", {})
    avoid = {int(a, 16) for a in cfg.get("avoid", [])}
    exclude = {int(a, 16): why for a, why in cfg.get("exclude", {}).items()}
    blocks = [(int(a, 16), int(b["rom"], 16), int(b["size"], 16)) for a, b in cfg.get("wram", {}).items()]
    if blocks:
        global rom_read
        rom_read = autogen_ext.install_wram(blocks, [autogen_ext.autogen, callgraph])
    t = cfg.get("tasks", {})
    tasks["yield"] = {int(a, 16) for a in t.get("yield", [])}
    tasks["exit"] = {int(a, 16) for a in t.get("exit", [])}
    if "task_id" in t:
        tasks["task_id"] = int(t["task_id"], 16)
    if "task_start" in t:
        tasks["task_start"] = int(t["task_start"], 16)
    return avoid, exclude, tasks


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("rom")
    ap.add_argument("profile")
    ap.add_argument("gen_dir")
    ap.add_argument("--prefix", default="game", help="id do jogo: nome do arquivo e prefixo dos símbolos")
    ap.add_argument("--config", help="recomp.toml com [recomp].avoid, [recomp.exclude] e [recomp.tasks]")
    ap.add_argument("--fibers", action="store_true",
                    help="gera também as rotinas que alcançam um ponto de troca de tarefa "
                         "(marcadas como 'precisa de fiber')")
    ap.add_argument("--call-width", choices=("propagate", "refuse", "off"), default="propagate",
                    help="M/X depois de JSR/JSL (ver autogen_ext.py); padrão: propagate")
    ap.add_argument("--validated", nargs="+", metavar="LOG",
                    help="relatórios do --recomp validate; só gera as rotinas aprovadas")
    args = ap.parse_args()
    for stream in (sys.stdout, sys.stderr):
        stream.reconfigure(encoding="utf-8")  # pipes no Windows usam cp1252
    avoid, manual_exclude, tasks = load_config(args.config)
    switch_points = tasks["yield"] | tasks["exit"]
    switch_norm = {_norm(a) for a in switch_points}

    os.makedirs(args.gen_dir, exist_ok=True)
    list_path = os.path.join(args.gen_dir, "routines.txt")
    out_c = os.path.join(args.gen_dir, f"{args.prefix}_gen.c")

    routines = read_list(list_path)
    before = len(routines)
    new, multi = read_profile(args.profile)
    multi_path = os.path.join(args.gen_dir, "multi_mx.txt")
    if os.path.exists(multi_path):
        with open(multi_path, encoding="utf-8") as f:
            multi |= {int(line.split()[0], 16) for line in f if line.strip() and not line.startswith("#")}
    for addr, entry in new.items():
        if addr in routines and routines[addr] != entry:
            multi.add(addr)  # profile novo contradiz a lista acumulada
    with open(multi_path, "w", encoding="utf-8", newline="\n") as f:
        f.write("# Rotinas chamadas com mais de uma largura de M/X. Gerado por build_gen.py.\n")
        for addr in sorted(multi):
            f.write(f"{addr:06X}\n")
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
    exit_widths = None
    if args.call_width != "off":
        exit_widths = autogen_ext.exit_width_analyzer(data, switch_norm)
    excluded = {a: why for a, why in manual_exclude.items() if a in routines}
    for addr in routines:
        if _norm(addr) in switch_norm:
            excluded[addr] = "ponto de troca de tarefa ([recomp.tasks]): roda sempre o original"
    if avoid:
        for addr, path in find_paths(data, routines, avoid, exit_widths).items():
            if path and addr not in excluded:
                excluded[addr] = "alcança [recomp].avoid: " + " -> ".join(f"${a:06X}" for a in path)
    needs_fiber = {}
    if switch_points:
        for addr, path in find_paths(data, routines, switch_points, exit_widths).items():
            if not path or addr in excluded:
                continue
            via = " -> ".join(f"${a:06X}" for a in path)
            if args.fibers:
                needs_fiber[addr] = via
            else:
                excluded[addr] = "alcança yield (sem --fibers): " + via
    if args.validated:
        report = read_validation(args.validated)
        for addr in routines:
            if addr in excluded:
                continue
            calls, fails = report.get(addr, (0, 0))
            if addr in needs_fiber:
                continue  # o validador por rotina não roda o que cede a vez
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
    print(f"build_gen: {len(excluded)} excluídas (ver excluded.txt), {len(to_lift)} vão para o autogen"
          f" ({sum(1 for a in to_lift if a in needs_fiber)} precisam de fiber)")
    with open(os.path.join(args.gen_dir, "needs_fiber.txt"), "w", encoding="utf-8", newline="\n") as f:
        for addr in sorted(needs_fiber):
            f.write(f"{addr:06X} {needs_fiber[addr]}\n")

    cmd = [sys.executable, "-I", AUTOGEN_EXT, args.rom, lift_list, out_c]
    if switch_points:
        cmd += ["--extern", ",".join(f"{a:06X}" for a in sorted(switch_points))]
    cmd += ["--call-width", args.call_width]
    if autogen_ext.WRAM:
        cmd += ["--wram", ",".join(f"{t:06X}={r:06X}:{n:X}" for t, r, n in autogen_ext.WRAM)]
    result = subprocess.run(cmd, capture_output=True, text=True)
    sys.stdout.write(result.stdout)
    sys.stderr.write(result.stderr)
    if result.returncode != 0:
        return result.returncode

    with open(out_c, encoding="utf-8") as f:
        text = f.read()
    # Chamadas pelo despacho do projeto (ver backends/snes/snes_call.h).
    text = text.replace("func_table_call_jsr(", "snes_call_jsr(").replace("func_table_call(", "snes_call_jsl(")
    text = text.replace("#include <snesrecomp/gen_ops.h>",
                        "#include <snesrecomp/gen_ops.h>\n#include \"snes_call.h\"", 1)
    # O autogen.py nomeia tudo gen_*; dois jogos têm rotinas no mesmo endereço.
    prefix = args.prefix
    text = re.sub(r"\bgen_(?=[0-9A-F]{6}\b|register_all\b)", f"{prefix}_gen_", text)
    with open(out_c, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    lifted = [int(a, 16) for a in REGISTER_RE.findall(text)]
    def addr_list(values):
        return ", ".join(f"0x{a:06X}" for a in sorted(values)) or "0"

    table = ["", "/* Tabela acrescentada por tools/recompiler/build_gen.py. */",
             "typedef struct GenRoutine { unsigned addr; int is_long; int needs_fiber; int entry_p; } GenRoutine;",
             f"const int {prefix}_gen_table_version = {GEN_TABLE_VERSION};",
             f"const GenRoutine {prefix}_gen_routines[] = {{"]
    for addr in lifted:
        table.append(f"    {{0x{addr:06X}, {1 if routines[addr][1] == 'JSL' else 0}, "
                     f"{1 if addr in needs_fiber else 0}, 0x{routines[addr][0] & 0x30:02X}}},")
    if not lifted:
        table.append("    {0, 0, 0, 0},")
    table.append("};")
    table.append(f"const int {prefix}_gen_routine_count = {len(lifted)};")
    table.append("/* [recomp.tasks] do recomp.toml (não vem da ROM). */")
    table.append("typedef struct GenTasks { unsigned task_id, task_start; const unsigned *yield; int yield_count;"
                 " const unsigned *exit; int exit_count; } GenTasks;")
    table.append(f"static const unsigned gen_task_yield[] = {{{addr_list(tasks['yield'])}}};")
    table.append(f"static const unsigned gen_task_exit[] = {{{addr_list(tasks['exit'])}}};")
    table.append(f"const GenTasks {prefix}_gen_tasks = {{0x{tasks['task_id'] or 0:06X}, 0x{tasks['task_start'] or 0:06X}, "
                 f"gen_task_yield, {len(tasks['yield'])}, gen_task_exit, {len(tasks['exit'])}}};")
    with open(out_c, "a", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(table) + "\n")
    print(f"build_gen: tabela com {len(lifted)} rotinas acrescentada a {out_c}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

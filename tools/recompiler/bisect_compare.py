#!/usr/bin/env python3
"""
bisect_compare.py: acha as rotinas geradas que divergem da ROM original,
usando o comparador por quadro do mmx1 (--compare) e testes em grupo.

  python -I tools/recompiler/bisect_compare.py <mmx1.exe> <rom> <gen dir> <trabalho>
         [--base lista.txt] [--frames 4500] [--jobs 12] [--group 10] [--fibers]

1. Base: as rotinas de --base (já aprovadas); sem --base, nenhuma.
2. Candidatas: as rotinas registradas em <gen>/<prefixo>_gen.c que não estão
   na base.
3. Cada grupo de candidatas roda junto com a base até --frames, com a entrada
   de games/mmx1/scripts/pad_intro.sh. O grupo passa se o comparador não vê
   nenhum quadro divergente e o número de quadros com lag não passa muito do
   da base (lag demais quer dizer que o jogo travou).
4. Grupo reprovado é dividido ao meio até sobrar a rotina culpada.
5. No fim, roda base + todas as aprovadas juntas, para pegar interações.

Escreve <trabalho>/approved.txt e <trabalho>/rejected.txt (endereços).
"""
import argparse
import concurrent.futures as cf
import os
import re
import subprocess
import sys

REGISTER_RE = re.compile(r"func_table_register\(0x([0-9A-Fa-f]{6}),")
SUMMARY_RE = re.compile(r"frame_compare: (\d+) quadros, (\d+) divergentes .*?, (\d+) com lag")


def pad_intro():
    pad = ["900:START", "1550:START", "1650:START"]
    for f in range(2400, 9001, 120):
        pad += [f"{f}-{f + 100}:RIGHT", f"{f + 10}:B", f"{f + 30}:Y", f"{f + 60}:Y", f"{f + 80}:B"]
    return " ".join(pad)


def read_addrs(path):
    out = set()
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.split("#")[0].strip()
            if line:
                out.add(int(line.split()[0], 16))
    return out


class Runner:
    def __init__(self, args):
        self.args = args
        self.n = 0

    def run(self, routines, tag):
        self.n += 1
        d = os.path.join(self.args.work, f"run_{self.n:04d}_{tag}")
        os.makedirs(d, exist_ok=True)
        lst = os.path.join(d, "only.txt")
        with open(lst, "w", encoding="utf-8") as f:
            for a in sorted(routines):
                f.write(f"{a:06X}\n")
        env = dict(os.environ)
        env["SNESRECOMP_PAD_SCRIPT"] = pad_intro()
        env["SNESRECOMP_EXIT_FRAME"] = str(self.args.frames + 1)
        cmd = [self.args.exe, "--headless", self.args.rom, "--recomp", "on",
               "--recomp-only", lst, "--compare", "3"]
        if self.args.fibers:
            cmd += ["--fibers", "on"]
        with open(os.path.join(d, "err.txt"), "w", encoding="utf-8", errors="replace") as err:
            try:
                subprocess.run(cmd, cwd=d, env=env, stdout=subprocess.DEVNULL, stderr=err,
                               timeout=self.args.timeout)
            except subprocess.TimeoutExpired:
                # Laço preso (ex.: CPU na armadilha $808097 com o interpretador abortando
                # a cada chamada): o executável não chega ao quadro de saída.
                return None, d
        text = open(os.path.join(d, "err.txt"), encoding="utf-8", errors="replace").read()
        m = SUMMARY_RE.search(text)
        if not m:
            return None, d  # caiu antes do fim
        return (int(m.group(2)), int(m.group(3))), d


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("exe")
    ap.add_argument("rom")
    ap.add_argument("gen_dir")
    ap.add_argument("work")
    ap.add_argument("--base")
    ap.add_argument("--frames", type=int, default=4500)
    ap.add_argument("--jobs", type=int, default=12)
    ap.add_argument("--group", type=int, default=10)
    ap.add_argument("--fibers", action="store_true")
    ap.add_argument("--lag-margin", type=int, default=40)
    ap.add_argument("--timeout", type=int, default=600,
                    help="segundos por execução; estourou conta como reprovada")
    args = ap.parse_args()
    for stream in (sys.stdout, sys.stderr):
        stream.reconfigure(encoding="utf-8")
    os.makedirs(args.work, exist_ok=True)

    gen_c = [f for f in os.listdir(args.gen_dir) if f.endswith("_gen.c")][0]
    lifted = {int(a, 16) for a in REGISTER_RE.findall(open(os.path.join(args.gen_dir, gen_c)).read())}
    base = read_addrs(args.base) & lifted if args.base else set()
    cand = sorted(lifted - base)
    runner = Runner(args)

    result, d = runner.run(base, "base")
    if result is None or result[0]:
        print(f"a base já falha ({result}); ver {d}")
        return 1
    base_lag = result[1]
    print(f"base: {len(base)} rotinas, {base_lag} quadros com lag; {len(cand)} candidatas", flush=True)

    def ok(res):
        return res is not None and res[0] == 0 and res[1] <= base_lag + args.lag_margin

    approved, rejected = [], []
    groups = [cand[i:i + args.group] for i in range(0, len(cand), args.group)]
    with cf.ThreadPoolExecutor(max_workers=args.jobs) as pool:
        while groups:
            futures = {pool.submit(runner.run, base | set(g), f"g{len(g)}_{g[0]:06X}"): g for g in groups}
            groups = []
            for fut in cf.as_completed(futures):
                g = futures[fut]
                res, d = fut.result()
                names = " ".join(f"{a:06X}" for a in g)
                if ok(res):
                    approved += g
                    print(f"ok    {res} {names}", flush=True)
                elif len(g) == 1:
                    rejected += g
                    print(f"FALHA {res} {names}  ({d})", flush=True)
                else:
                    print(f"split {res} {len(g)} rotinas", flush=True)
                    half = len(g) // 2
                    groups += [g[:half], g[half:]]

    final, d = runner.run(base | set(approved), "final")
    print(f"final: base + {len(approved)} aprovadas -> {final} ({d})")
    with open(os.path.join(args.work, "approved.txt"), "w", encoding="utf-8") as f:
        for a in sorted(base | set(approved)):
            f.write(f"{a:06X}\n")
    with open(os.path.join(args.work, "rejected.txt"), "w", encoding="utf-8") as f:
        for a in sorted(rejected):
            f.write(f"{a:06X}\n")
    print(f"aprovadas: {len(base) + len(approved)}, rejeitadas: {len(rejected)}")
    return 0 if ok(final) else 2


if __name__ == "__main__":
    sys.exit(main())

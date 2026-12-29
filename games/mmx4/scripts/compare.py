"""Compara o código gerado com o interpretador no jogo inteiro.

Cada caso liga o console, escolhe X ou Zero, espera a Sky Lagoon começar e
pede ao próprio jogo outra fase, trecho e checkpoint. Dali em diante os
botões são automáticos e os dois lados têm que dar o mesmo estado em todos os
quadros. A energia fica cheia, para a partida não acabar no meio.

    python games/mmx4/scripts/compare.py [--jobs 8] [--frames 1500]
        [--only 4.1] [--who x|zero] [--checkpoints first|last|all]
        [--shots pasta] [--coverage pasta] [--seed 1]
        [--view] [--extra "--wide 53 --mid 1"]

{name} no --extra vira o nome do caso ("--objects pasta/{name}").

--view só roda o código gerado (rápido), para ver as telas ou conferir as
melhorias; --extra passa mais opções ao psx-run.

Sai com 1 se algum caso divergir.
"""
import argparse
import concurrent.futures
import pathlib
import subprocess
import sys
import tempfile
import time

ROOT = pathlib.Path(__file__).resolve().parents[3]
PADS = ROOT / 'games/mmx4/scripts/pads'

STAGES = ['Sky Lagoon', 'Jungle', 'Snow Base', 'Bio Laboratory', 'Volcano', 'Marine Base', 'Cyber Space',
          'Air Force', 'Military Train', 'Memorial Hall', 'Space Port', 'Final Weapon 1', 'Final Weapon 2']
# quantos checkpoints há em cada trecho de cada fase
CHECKPOINTS = [(3, 3), (5, 6), (5, 4), (4, 4), (2, 4), (1, 2), (6, 2), (3, 4), (3, 4), (1, 0), (3, 0), (2, 3),
               (19, 2)]

WARP = 3000      # a Sky Lagoon já começou, com qualquer um dos dois
START = 3850     # fim do carregamento


def run(args, case):
    who, stage, area, point = case
    name = f'{who}-{stage:X}-{area}-{point:02d}'
    end = START + args.frames
    cmd = [str(args.exe), str(args.disc), '--load', str(args.tmp / f'{who}.sav'), '--native' if args.view else '--compare', '1', '--frames', str(end),
           '--poke', f'{WARP}:801721CC={stage:02X},801721CD={area:02X},801721C0=00000004',
           # o jogo zera o checkpoint ao pedir a fase e só o lê no fim da carga,
           # perto do quadro WARP + 750
           '--poke', f'{WARP + 2}-{START}:801721DD={point:02X}',
           '--poke', f'{WARP}-{end}:80141924=20', '--monkey', f'{START}:{args.seed}']
    cmd += args.extra.replace('{name}', name).split()
    if args.shots:
        cmd += ['--shot', f'{START + 60}-{end}/{args.every}:{args.shots / name}']
    if args.mid_check:
        cmd += ['--mid', '1', '--mid-check', f'{START + 60}-{end}/{args.every}:{args.mid_check / name}']
    if args.coverage:
        cmd += ['--coverage', str(args.coverage / f'{name}.txt')]
    t = time.time()
    r = subprocess.run(cmd, capture_output=True, text=True, encoding='utf-8', errors='replace')
    lines = [x for x in r.stdout.splitlines() if x and not x.startswith(('captura', 'ResetGraph', 'CD_init'))]
    return name, r.returncode, lines, time.time() - t


def prepare(args, who):
    """Do boot ao começo da Sky Lagoon, uma vez só para todos os casos."""
    subprocess.run([str(args.exe), str(args.disc), '--native', '1', '--frames', str(WARP - 1),
                    '--pad', str(PADS / f'intro_{who}.pad'), '--save', f'{WARP - 1}:{args.tmp / who}.sav'],
                   check=True, stdout=subprocess.DEVNULL)


def main():
    sys.stdout.reconfigure(encoding='utf-8')
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--exe', type=pathlib.Path, default=ROOT / 'build/windows-msvc/Release/psx-run.exe')
    ap.add_argument('--disc', type=pathlib.Path, default=ROOT / 'roms/Mega Man X4 (USA).cue')
    ap.add_argument('--jobs', type=int, default=8)
    ap.add_argument('--frames', type=int, default=1500)
    ap.add_argument('--only', action='append', default=[], help='fase ou fase.trecho')
    ap.add_argument('--who', choices=['x', 'zero'])
    ap.add_argument('--checkpoints', choices=['first', 'last', 'all'], default='first')
    ap.add_argument('--shots', type=pathlib.Path)
    ap.add_argument('--every', type=int, default=300)
    ap.add_argument('--mid-check', type=pathlib.Path, help='pasta: confere o quadro do meio (com --view e --every)')
    ap.add_argument('--coverage', type=pathlib.Path)
    ap.add_argument('--seed', type=int, default=1)
    ap.add_argument('--view', action='store_true')
    ap.add_argument('--extra', default='')
    args = ap.parse_args()
    for d in (args.shots, args.coverage):
        if d:
            d.mkdir(parents=True, exist_ok=True)
    cases = []
    for who in ([args.who] if args.who else ['x', 'zero']):
        for stage, counts in enumerate(CHECKPOINTS):
            for area, n in enumerate(counts):
                if not n or (args.only and str(stage) not in args.only and f'{stage}.{area}' not in args.only):
                    continue
                points = {'first': [0], 'last': [n - 1], 'all': range(n)}[args.checkpoints]
                cases += [(who, stage, area, p) for p in points]
    bad = 0
    t = time.time()
    with tempfile.TemporaryDirectory() as tmp, concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        args.tmp = pathlib.Path(tmp)
        list(pool.map(lambda w: prepare(args, w), {c[0] for c in cases}))
        for name, code, lines, secs in pool.map(lambda c: run(args, c), cases):
            stage = STAGES[int(name.split('-')[1], 16)]
            print(f'{"PASS" if code == 0 else "FAIL"} {name} {stage} ({secs:.0f} s) {lines[-1] if lines else ""}')
            if code:
                bad += 1
                print('    ' + '\n    '.join(lines[-30:]))
    print(f'{len(cases) - bad} de {len(cases)} casos sem divergência em {time.time() - t:.0f} s')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())

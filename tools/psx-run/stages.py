"""Roda todas as fases de um jogo de PlayStation no psx-run, em paralelo.

É a base de games/mmx4/scripts/compare.py e games/mmx5/scripts/compare.py, que
dizem quais são as fases e como ir para cada uma. Cada caso parte de um estado
gravado no começo do jogo, pede ao próprio jogo outra fase, trecho e ponto de
retorno e, dali em diante, aperta botões sozinho.

    compare.py [--jobs 8] [--frames 1500] [--only 4.1] [--who x|zero]
        [--checkpoints first|last|all] [--shots pasta] [--coverage pasta]
        [--seed 1] [--view] [--extra "--wide 53 --mid 1"] [--patch mod]

Sem --view, o código gerado e o interpretador rodam lado a lado e têm que dar
o mesmo estado em todos os quadros. --view só roda o código gerado (rápido),
para ver as telas ou conferir as melhorias. --extra passa mais opções ao
psx-run; {name} nele vira o nome do caso ("--objects pasta/{name}").
--patch aplica um mod ao disco antes.

Sai com 1 se algum caso falhar.
"""
import argparse
import concurrent.futures
import dataclasses
import pathlib
import subprocess
import sys
import tempfile
import time
import typing

ROOT = pathlib.Path(__file__).resolve().parents[2]


@dataclasses.dataclass
class Game:
    disc: str
    stages: list            # nomes
    checkpoints: list       # quantos pontos de retorno há em cada trecho de cada fase
    pads: dict              # personagem: roteiro do boot até a primeira fase começar
    warp: int               # a primeira fase já começou, com qualquer personagem
    start: int              # fim do carregamento da fase pedida
    pokes: typing.Callable  # (who, stage, area, point, warp, start, end) -> opções --poke
    prepare: list = dataclasses.field(default_factory=list)  # mais opções até a primeira fase


def run(game, args, case):
    who, stage, area, point = case
    name = f'{who}-{stage:X}-{area}-{point:02d}'
    end = game.start + args.frames
    cmd = [str(args.exe), str(args.disc), '--load', str(args.tmp / f'{who}.sav'),
           '--native' if args.view else '--compare', '1', '--frames', str(end),
           '--monkey', f'{game.start}:{args.seed}'] + patch(args)
    for p in game.pokes(who, stage, area, point, game.warp, game.start, end):
        cmd += ['--poke', p]
    cmd += args.extra.replace('{name}', name).split()
    if args.shots:
        cmd += ['--shot', f'{game.start + 60}-{end}/{args.every}:{args.shots / name}']
    if args.mid_check:
        cmd += ['--mid', '1', '--mid-check', f'{game.start + 60}-{end}/{args.every}:{args.mid_check / name}']
    if args.coverage:
        cmd += ['--coverage', str(args.coverage / f'{name}.txt')]
    t = time.time()
    r = subprocess.run(cmd, capture_output=True, text=True, encoding='utf-8', errors='replace')
    lines = [x for x in (r.stdout + r.stderr).splitlines() if x and not x.startswith(('captura', 'ResetGraph', 'CD_init'))]
    return name, r.returncode, lines, time.time() - t


def patch(args):
    return ['--patch', str(args.patch), '--patch-cache', str(args.cache or args.tmp / 'disc')] if args.patch else []


def prepare(game, args, who):
    """Do boot ao começo da primeira fase, uma vez só para todos os casos."""
    subprocess.run([str(args.exe), str(args.disc), '--native', '1', '--frames', str(game.warp - 1),
                    '--pad', str(game.pads[who]), '--save', f'{game.warp - 1}:{args.tmp / who}.sav']
                   + game.prepare + patch(args), check=True, stdout=subprocess.DEVNULL)


def main(game):
    sys.stdout.reconfigure(encoding='utf-8')
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--exe', type=pathlib.Path, default=ROOT / 'build/windows-msvc/Release/psx-run.exe')
    ap.add_argument('--disc', type=pathlib.Path, default=ROOT / 'roms' / game.disc)
    ap.add_argument('--patch', type=pathlib.Path, help='mod em PPF ou xdelta')
    ap.add_argument('--cache', type=pathlib.Path, help='onde guardar o disco com o mod (sem isto é refeito a cada vez)')
    ap.add_argument('--jobs', type=int, default=8)
    ap.add_argument('--frames', type=int, default=1500)
    ap.add_argument('--only', action='append', default=[], help='fase ou fase.trecho')
    ap.add_argument('--who', choices=list(game.pads))
    ap.add_argument('--checkpoints', choices=['first', 'last', 'all'], default='first')
    ap.add_argument('--shots', type=pathlib.Path)
    ap.add_argument('--every', type=int, default=300)
    ap.add_argument('--mid-check', type=pathlib.Path, help='pasta: confere o quadro do meio (com --view e --every)')
    ap.add_argument('--coverage', type=pathlib.Path)
    ap.add_argument('--seed', type=int, default=1)
    ap.add_argument('--view', action='store_true')
    ap.add_argument('--extra', default='')
    args = ap.parse_args()
    for d in (args.shots, args.coverage, args.mid_check):
        if d:
            d.mkdir(parents=True, exist_ok=True)
    cases = []
    for who in ([args.who] if args.who else list(game.pads)):
        for stage, counts in enumerate(game.checkpoints):
            for area, n in enumerate(counts):
                if not n or (args.only and str(stage) not in args.only and f'{stage}.{area}' not in args.only):
                    continue
                points = {'first': [0], 'last': [n - 1], 'all': range(n)}[args.checkpoints]
                cases += [(who, stage, area, p) for p in points]
    bad = 0
    t = time.time()
    with tempfile.TemporaryDirectory() as tmp, concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        args.tmp = pathlib.Path(tmp)
        people = sorted({c[0] for c in cases})
        if args.patch:  # o primeiro faz o disco com o mod; os outros só leem
            prepare(game, args, people.pop(0))
        list(pool.map(lambda w: prepare(game, args, w), people))
        for name, code, lines, secs in pool.map(lambda c: run(game, args, c), cases):
            stage = game.stages[int(name.split('-')[1], 16)]
            print(f'{"PASS" if code == 0 else "FAIL"} {name} {stage} ({secs:.0f} s) {lines[-1] if lines else ""}', flush=True)
            if code:
                bad += 1
                print('    ' + '\n    '.join(lines[-30:]))
    print(f'{len(cases) - bad} de {len(cases)} casos sem {"erro" if args.view else "divergência"} em {time.time() - t:.0f} s')
    return 1 if bad else 0

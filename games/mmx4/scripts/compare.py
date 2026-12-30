"""Roda todas as fases do X4, com X e Zero. Opções: tools/psx-run/stages.py.

    python games/mmx4/scripts/compare.py --who x
"""
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools/psx-run'))
import stages  # noqa: E402

PADS = ROOT / 'games/mmx4/scripts/pads'


def pokes(_who, stage, area, point, warp, start, end):
    return [f'{warp}:801721CC={stage:02X},801721CD={area:02X},801721C0=00000004',
            # o jogo zera o ponto de retorno ao pedir a fase e só o lê no fim
            # da carga, perto do quadro warp + 750
            f'{warp + 2}-{start}:801721DD={point:02X}',
            # energia cheia, para a partida não acabar no meio
            f'{warp}-{end}:80141924=20']


sys.exit(stages.main(stages.Game(
    disc='Mega Man X4 (USA).cue',
    stages=['Sky Lagoon', 'Jungle', 'Snow Base', 'Bio Laboratory', 'Volcano', 'Marine Base', 'Cyber Space',
            'Air Force', 'Military Train', 'Memorial Hall', 'Space Port', 'Final Weapon 1', 'Final Weapon 2'],
    checkpoints=[(3, 3), (5, 6), (5, 4), (4, 4), (2, 4), (1, 2), (6, 2), (3, 4), (3, 4), (1, 0), (3, 0), (2, 3),
                 (19, 2)],
    pads={'x': PADS / 'intro_x.pad', 'zero': PADS / 'intro_zero.pad'},
    warp=3000, start=3850, pokes=pokes)))

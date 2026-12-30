"""Roda todas as fases do X6, com X e Zero. Opções: tools/psx-run/stages.py.

    python games/mmx6/scripts/compare.py --who x
    python games/mmx6/scripts/compare.py --view --shots scratch/x6 --only 3
"""
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools/psx-run'))
import stages  # noqa: E402

PADS = ROOT / 'games/mmx6/scripts/pads'


def pokes(who, stage, area, point, warp, start, end):
    zero = who == 'zero'
    # estado 7: carrega o personagem e, em seguida (8), a fase
    return [f'{warp}:800CCF08={zero:02X},800CCF2E={5 if zero else 0:02X},800CCEDC={stage:02X},800CCEDD={area:02X},800CCED0=00000007',
            # a carga zera o ponto de retorno e só o lê no fim
            f'{warp + 2}-{start - 60}:800CCEED={point:02X}',
            # energia cheia, para a partida não acabar no meio
            f'{warp}-{end}:800970FC=20']


SECRET = 'Área secreta: '
sys.exit(stages.main(stages.Game(
    disc='Mega Man X6 (USA) (v1.1).cue',
    # a 11 são as cenas da história e a 13 a 15, telas
    stages=['Eurasia Ruins', 'Amazon Area', 'North Pole Area', 'Magma Area', 'Recycle Lab', 'Central Museum', 'Inami Temple',
            'Laser Institute', 'Weapon Center', '', '', '', 'Secret Lab 3', '', '', '', 'Secret Lab 1', 'Secret Lab 2-1',
            'Secret Lab 2-2', SECRET + 'Amazon e North Pole', SECRET + 'Magma e Recycle', SECRET + 'Museum e Inami',
            SECRET + 'Laser e Weapon'],
    checkpoints=[(3, 0), (3, 0), (6, 0), (8, 0), (1, 2), (3, 0), (6, 0), (4, 0), (2, 0), (0, 0), (0, 0), (0, 0), (2, 2),
                 (0, 0), (0, 0), (0, 0), (5, 0), (4, 0), (5, 0), (2, 2), (2, 2), (2, 2), (2, 2)],
    pads={'x': PADS / 'intro.pad', 'zero': PADS / 'intro.pad'},
    warp=2700, start=3300, pokes=pokes)))

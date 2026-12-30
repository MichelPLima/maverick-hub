"""Roda todas as fases do X5, com X e Zero. Opções: tools/psx-run/stages.py.

    python games/mmx5/scripts/compare.py --who x
    python games/mmx5/scripts/compare.py --patch "Mega Man X5 Tweaks.xdelta" --cache scratch/tweaks.disc
"""
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tools/psx-run'))
import stages  # noqa: E402

PADS = ROOT / 'games/mmx5/scripts/pads'


def pokes(who, stage, area, point, warp, start, end):
    # estado 7: carrega o personagem e, em seguida (8), a fase
    return [f'{warp}:800D1C44={who == "zero":02X},800D1C0C={stage:02X},800D1C0D={area:02X},800D1C00=00000007',
            # o jogo zera o ponto de retorno ao pedir a fase e só o lê no fim
            # da carga, um quadro antes de ela começar
            f'{warp + 2}-{start - 60}:800D1C1D={point:02X}',
            # energia cheia, para a partida não acabar no meio
            f'{warp}-{end}:8009A0FC=20']


sys.exit(stages.main(stages.Game(
    disc='Mega Man X5 (USA).cue',
    # a 11 são as cenas da história e a 13 a 15, telas de escolha
    stages=['Opening', 'Grizzly Slash', 'Dark Dizzy', 'Duff McWhalen', 'Mattrex', 'Squid Adler', 'Izzy Glow',
            'Axle the Red', 'The Skiver', 'Dynamo 1', 'Dynamo 2', '', 'Zero Space 4', '', '', '', 'Zero Space 1',
            'Zero Space 2', 'Zero Space 3', '', '', '', 'Training'],
    # o mod Tweaks tem um terceiro no Training, que no original é lixo
    checkpoints=[(4, 0), (5, 0), (2, 3), (7, 0), (3, 2), (5, 0), (2, 5), (8, 0), (5, 0), (1, 0), (1, 0), (0, 0),
                 (22, 0), (0, 0), (0, 0), (0, 0), (4, 0), (4, 0), (3, 0), (0, 0), (0, 0), (0, 0), (2, 0)],
    pads={'x': PADS / 'intro.pad', 'zero': PADS / 'intro.pad'},
    warp=3700, start=4950, pokes=pokes)))

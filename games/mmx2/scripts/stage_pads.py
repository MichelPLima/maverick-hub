"""Gera os trajetos das fases do X2 (games/mmx2/scripts/pads/*.pad).

Uso: python -I games/mmx2/scripts/stage_pads.py [pasta]

Cada trajeto sai do boot: PASS WORD, a senha, a seleção de fases (pronta no
quadro SELECT_READY), o cursor até a fase, B para escolher e, na fase, blocos
de 120 quadros andando para a direita com pulo, tiro e dash. O X não termina
a fase: o trajeto serve para cobertura (profile, geração e comparação por
quadro), não para jogar.

O número da fase é o valor de $1FAD depois da escolha. A seleção tem duas
linhas de quadros; o cursor começa no Wire Sponge, em cima à esquerda.
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from password_pad import password_steps  # noqa: E402

PASSWORD = "1528383434512281"      # nenhum chefe vencido
PASSWORD_ALL = "7561385435248281"  # os oito vencidos: X-Hunters
BOOT = ["900:START", "1150:DOWN", "1200:START"]
SELECT_READY = 2450
CURSOR_START = 2500
CURSOR_GAP = 40
PLAY_FROM = 2950
BLOCKS = 32  # 32 x 120 quadros
END = PLAY_FROM + BLOCKS * 120

# nome do arquivo -> (teclas do cursor, descrição)
STAGES = {
    "sponge": ([], "Wire Sponge"),
    "moth": (["RIGHT"], "Morph Moth"),
    "stag": (["RIGHT", "RIGHT", "RIGHT"], "Flame Stag"),
    "centipede": (["LEFT"], "Magna Centipede"),
    "ostrich": (["DOWN"], "Overdrive Ostrich"),
    "crab": (["DOWN", "RIGHT"], "Bubble Crab"),
    "gator": (["DOWN", "RIGHT", "RIGHT"], "Wheel Gator"),
    "snail": (["DOWN", "LEFT"], "Crystal Snail"),
}


def play_lines(play_from=PLAY_FROM, blocks=BLOCKS):
    lines = []
    for b in range(blocks):
        s = play_from + b * 120
        lines.append(f"{s}-{s + 100}:RIGHT {s + 10}-{s + 30}:B {s + 40}:Y {s + 60}:Y "
                     f"{s + 75}:A {s + 90}-{s + 105}:B")
    return lines


def stage_pad(name, password, keys):
    pw, _ = password_steps(password, 1480)
    lines = [
        f"# {name}, a partir do boot. Gerado por games/mmx2/scripts/stage_pads.py.",
        f"# Senha {password}; seleção de fases pronta no quadro {SELECT_READY}.",
        f"# Rodar até o quadro {END}. Com save state da seleção: --load-state {SELECT_READY}:arquivo.",
        " ".join(BOOT),
    ]
    for i in range(0, len(pw), 8):
        lines.append(" ".join(pw[i:i + 8]))
    f = CURSOR_START
    cursor = []
    for k in keys:
        cursor.append(f"{f}:{k}")
        f += CURSOR_GAP
    cursor.append(f"{f + 20}:B")
    lines.append(" ".join(cursor))
    return "\n".join(lines + play_lines()) + "\n"


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "pads")
    files = {n: (PASSWORD, k, d) for n, (k, d) in STAGES.items()}
    files["hunter1"] = (PASSWORD_ALL, [], "primeira fase dos X-Hunters")
    for name, (password, keys, title) in files.items():
        path = os.path.join(out, f"{name}.pad")
        with open(path, "w", encoding="utf-8", newline="\n") as fp:
            fp.write(stage_pad(title, password, keys))
        print(path)


if __name__ == "__main__":
    main()

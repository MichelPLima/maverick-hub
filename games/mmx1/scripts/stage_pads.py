"""Gera os trajetos das oito fases dos chefes (games/mmx1/scripts/pads/stageN.pad).

Uso: python -I games/mmx1/scripts/stage_pads.py [pasta]

Cada trajeto sai do boot: PASS WORD, a senha 3475 5668 2581 (nenhum chefe
vencido), a seleção de fases (pronta no quadro 3114), o cursor até a fase,
B para escolher e, na fase, blocos de 120 quadros andando para a direita com
pulo, tiro e dash. O X não termina a fase: o trajeto serve para cobertura
(profile, geração e comparação por quadro), não para jogar.

O número da fase é o valor de $1E65 depois da escolha. O cursor da seleção
anda num anel de 12 casas (8 chefes e as caixas STAGE, MAP, SPEC e MEGA MAN),
com volta nas pontas; as sequências abaixo foram achadas testando, com o
cursor começando na fase 1 (Launch Octopus). Na seleção, A e START não
escolhem: B e Y escolhem.
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from password_pad import password_steps  # noqa: E402

PASSWORD = "347556682581"
BOOT = ["900:START", "1550:START", "1700:DOWN", "1730:START"]
SELECT_READY = 3114  # quadro em que a seleção de fases aceita o controle
CURSOR_START = 3200
CURSOR_GAP = 40
PLAY_FROM = 3700  # depois do B, a fase começa perto do 4300
BLOCKS = 32       # 32 x 120 quadros
END = PLAY_FROM + BLOCKS * 120

# fase ($1E65) -> teclas do cursor, a partir da fase 1
STAGES = {
    1: [],                         # Launch Octopus (mar)
    2: ["RIGHT", "UP"],            # floresta
    3: ["LEFT", "DOWN"],           # mina
    4: ["DOWN", "RIGHT"],          # usina (interna, azul)
    5: ["LEFT", "DOWN", "DOWN"],   # aeroporto
    6: ["UP"],                     # fábrica (porta amarela)
    7: ["UP", "UP", "RIGHT"],      # torre
    8: ["RIGHT"],                  # gelo
}


def stage_pad(stage):
    keys = STAGES[stage]
    pw, _ = password_steps(PASSWORD, 1950)
    lines = [
        f"# Fase {stage} ($1E65) a partir do boot. Gerado por games/mmx1/scripts/stage_pads.py.",
        f"# Senha {PASSWORD} (nenhum chefe vencido); seleção de fases pronta no quadro {SELECT_READY}.",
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
    for b in range(BLOCKS):
        s = PLAY_FROM + b * 120
        lines.append(f"{s}-{s + 100}:RIGHT {s + 10}-{s + 30}:B {s + 40}:Y {s + 60}:Y "
                     f"{s + 75}:A {s + 90}-{s + 105}:B")
    return "\n".join(lines) + "\n"


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "pads")
    for stage in STAGES:
        path = os.path.join(out, f"stage{stage}.pad")
        with open(path, "w", encoding="utf-8", newline="\n") as fp:
            fp.write(stage_pad(stage))
        print(path)


if __name__ == "__main__":
    main()

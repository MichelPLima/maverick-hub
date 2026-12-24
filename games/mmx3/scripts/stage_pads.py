"""Gera os trajetos das fases do X3 (games/mmx3/scripts/pads/*.pad).

Uso: python -I games/mmx3/scripts/stage_pads.py [pasta]

Cada trajeto sai do boot: PASS WORD, a senha, a seleção de fases (pronta no
quadro SELECT_READY), o cursor até a fase, B para escolher e, na fase, blocos
de 120 quadros andando para a direita com pulo, tiro e dash. O X não termina
a fase: o trajeto serve para cobertura (profile, geração e comparação por
quadro), não para jogar.

O número da fase é o valor de $1FAE depois da escolha. A seleção tem duas
linhas de quadros com o X no centro da de cima; o cursor começa em cima à
esquerda, no Blast Hornet.
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from password_pad import password_steps  # noqa: E402

PASSWORD = "1648283431412241"      # nenhum chefe vencido
PASSWORD_ALL = "3661486433246221"  # os oito vencidos: laboratório do Doppler
BOOT = ["900:START", "1100:DOWN", "1150:START"]
PASSWORD_AT = 1400
SELECT_READY = 2400
SELECT_READY_ALL = 2750
CURSOR_GAP = 30
PLAY_AFTER = 1350  # da escolha até o X andar, com a apresentação do chefe
PLAY_AFTER_ALL = 400  # sem apresentação
BLOCKS = 32        # 32 x 120 quadros

# nome do arquivo -> (teclas do cursor, descrição)
STAGES = {
    "hornet": ([], "Blast Hornet"),
    "buffalo": (["RIGHT"], "Blizzard Buffalo"),
    "beetle": (["RIGHT", "RIGHT", "RIGHT"], "Gravity Beetle"),
    "seahorse": (["RIGHT", "RIGHT", "RIGHT", "RIGHT"], "Toxic Seahorse"),
    "catfish": (["DOWN"], "Volt Catfish"),
    "crawfish": (["DOWN", "RIGHT"], "Crush Crawfish"),
    "rhino": (["DOWN", "RIGHT", "RIGHT"], "Tunnel Rhino"),
    "tiger": (["DOWN", "RIGHT", "RIGHT", "RIGHT"], "Neon Tiger"),
}


def play_lines(play_from, blocks=BLOCKS):
    lines = []
    for b in range(blocks):
        s = play_from + b * 120
        lines.append(f"{s}-{s + 100}:RIGHT {s + 10}-{s + 30}:B {s + 40}:Y {s + 60}:Y "
                     f"{s + 75}:A {s + 90}-{s + 105}:B")
    return lines


def stage_pad(name, password, keys, ready, play_after):
    pw, _ = password_steps(password, PASSWORD_AT)
    f = ready + 10
    cursor = []
    for k in keys:
        cursor.append(f"{f}:{k}")
        f += CURSOR_GAP
    pick = ready + 160
    cursor.append(f"{pick}:START")
    play_from = pick + play_after
    lines = [
        f"# {name}, a partir do boot. Gerado por games/mmx3/scripts/stage_pads.py.",
        f"# Senha {password}; seleção de fases pronta no quadro {ready}.",
        f"# Rodar até o quadro {play_from + BLOCKS * 120}. Com save state da seleção: --load-state {ready}:arquivo.",
        " ".join(BOOT),
    ]
    for i in range(0, len(pw), 8):
        lines.append(" ".join(pw[i:i + 8]))
    lines.append(" ".join(cursor))
    return "\n".join(lines + play_lines(play_from)) + "\n"


def intro_pad():
    head = """# Boot, título, GAME START, o voo de abertura, a conversa com o Zero (START
# avança o texto) e a fase de introdução andando para a direita, atirando,
# pulando e com dash. Rodar até o quadro 8000.
900:START 1100:START
"""
    talk = [f"{f}:START" for f in range(2950, 3700, 50)]
    for i in range(0, len(talk), 8):
        head += " ".join(talk[i:i + 8]) + "\n"
    return head + "\n".join(play_lines(3750, 36)) + "\n"


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "pads")
    pads = {n: stage_pad(d, PASSWORD, k, SELECT_READY, PLAY_AFTER) for n, (k, d) in STAGES.items()}
    # Com os oito vencidos o cursor já começa no laboratório.
    pads["doppler1"] = stage_pad("primeira fase do laboratório do Doppler", PASSWORD_ALL, [], SELECT_READY_ALL,
                                 PLAY_AFTER_ALL)
    pads["intro"] = intro_pad()
    for name, text in pads.items():
        path = os.path.join(out, f"{name}.pad")
        with open(path, "w", encoding="utf-8", newline="\n") as fp:
            fp.write(text)
        print(path)


if __name__ == "__main__":
    main()

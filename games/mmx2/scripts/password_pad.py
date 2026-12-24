"""Gera o trecho de pad que digita uma senha do X2 na tela PASS WORD.

Uso: python password_pad.py SENHA [quadro_inicial]
  SENHA: 16 dígitos de 1 a 8 (espaços e hífens ignorados), na ordem da
  grade 4x4, da esquerda para a direita e de cima para baixo.

A tela começa com todos os dígitos em 1 e o cursor no canto de cima à
esquerda. Y aumenta o dígito, B diminui (de 1 volta para 8). Depois da
última linha vem o START, que confirma com o botão START.

Para chegar à tela, com as teclas padrão:
  900:START 1150:DOWN 1200:START
e a grade está pronta no quadro 1450.
"""
import sys

GAP = 12  # quadros entre dois toques (cada toque segura 4)


def password_steps(password, start):
    digits = [int(c) for c in password if c.isdigit()]
    if len(digits) != 16 or any(d < 1 or d > 8 for d in digits):
        raise SystemExit("a senha precisa de 16 dígitos de 1 a 8")
    steps = []
    f = start

    def press(btn):
        nonlocal f
        steps.append(f"{f}:{btn}")
        f += GAP

    for row in range(4):
        # Vai e volta: linhas pares da esquerda para a direita, ímpares ao contrário.
        cols = range(4) if row % 2 == 0 else range(3, -1, -1)
        for n, col in enumerate(cols):
            d = digits[row * 4 + col]
            up = d - 1          # toques de Y a partir do 1
            down = (9 - d) % 8  # toques de B
            for _ in range(min(up, down)):
                press("Y" if up <= down else "B")
            if n < 3:
                press("RIGHT" if row % 2 == 0 else "LEFT")
        press("DOWN")  # próxima linha (ou START, depois da última)
    press("START")
    return steps, f


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    start = int(sys.argv[2]) if len(sys.argv) > 2 else 1480
    steps, end = password_steps(sys.argv[1], start)
    print(f"# senha {sys.argv[1]}, digitada de {start} a {end}")
    for i in range(0, len(steps), 8):
        print(" ".join(steps[i:i + 8]))


if __name__ == "__main__":
    main()

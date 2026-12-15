"""Gera o trecho de pad que digita uma senha do X1 na tela PASS WORD.

Uso: python password_pad.py SENHA [quadro_inicial]
  SENHA: 12 dígitos de 1 a 8 (espaços e hífens ignorados), na ordem da
  grade 3x4, da esquerda para a direita e de cima para baixo.

A tela começa com todos os dígitos em 1 e o cursor no canto de cima à
esquerda. Y aumenta o dígito, B diminui (de 1 volta para 8). O cursor anda
com as setas. Depois do último dígito, o script desce até END e confirma com START.

Para chegar à tela, com as teclas padrão (sem passar pelo OPTION MODE):
  900:START 1550:START 1700:DOWN 1730:START
e a grade está pronta no quadro 1900.
"""
import sys

GAP = 12  # quadros entre dois toques (cada toque segura 4)


def password_steps(password, start):
    digits = [int(c) for c in password if c.isdigit()]
    if len(digits) != 12 or any(d < 1 or d > 8 for d in digits):
        raise SystemExit("a senha precisa de 12 dígitos de 1 a 8")
    steps = []
    f = start

    def press(btn):
        nonlocal f
        steps.append(f"{f}:{btn}")
        f += GAP

    for row in range(3):
        for col in range(4):
            d = digits[row * 4 + col]
            up = d - 1          # toques de Y a partir do 1
            down = (9 - d) % 8  # toques de B
            for _ in range(min(up, down)):
                press("Y" if up <= down else "B")
            if col < 3:
                press("RIGHT")
        press("DOWN")  # próxima linha (ou END, depois da última)
        if row < 2:
            for _ in range(3):
                press("LEFT")
    press("START")  # confirma em END
    return steps, f


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    start = int(sys.argv[2]) if len(sys.argv) > 2 else 1950
    steps, end = password_steps(sys.argv[1], start)
    print(f"# senha {sys.argv[1]}, digitada de {start} a {end}")
    for i in range(0, len(steps), 8):
        print(" ".join(steps[i:i + 8]))


if __name__ == "__main__":
    main()

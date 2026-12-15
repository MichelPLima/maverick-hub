"""Gera o ícone do Maverick Hub a partir da fonte pesada do core.

Desenho próprio: "MH" em letras cromadas (azul e vermelho) num painel de metal
com rebites, sobre o azul do hub. Lê os glifos de core/video/font_heavy.c, para
o ícone e a tela usarem a mesma letra.

Uso:
  python tools/art/app_icon.py            # mipmaps do Android
  python tools/art/app_icon.py --png X N  # um PNG de N pixels em X
"""
import os
import re
import sys

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
GRID = 24  # o ícone em pixels "lógicos"


def glyphs():
    src = open(os.path.join(ROOT, "core", "video", "font_heavy.c"), encoding="utf-8").read()
    out = {}
    for m in re.finditer(r"\{'(.)', \"([.# ]+)\"\}", src):
        out[m.group(1)] = m.group(2).split()
    return out


def rgb(h):
    return ((h >> 16) & 255, (h >> 8) & 255, h & 255, 255)


def lerp(a, b, t):
    return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(4))


CHROME = [rgb(0xF4FCFF), rgb(0x9CD4FF), rgb(0x2468E0), rgb(0x78BCFF)]
RED = [rgb(0xFFF0E0), rgb(0xFF9C80), rgb(0xC81810), rgb(0xFF6040)]


def band(stops, row):
    # Corpo de 8 linhas: metade de cima stops[0]->[1], de baixo [2]->[3].
    if row < 4:
        return lerp(stops[0], stops[1], row / 3)
    return lerp(stops[2], stops[3], (row - 4) / 3)


def draw():
    g = glyphs()
    im = Image.new("RGBA", (GRID, GRID), (0, 0, 0, 0))
    px = im.load()
    # Fundo: degradê azul profundo com moldura de metal.
    for y in range(GRID):
        for x in range(GRID):
            px[x, y] = lerp(rgb(0x1C3C84), rgb(0x0A1430), y / (GRID - 1))
    for i in range(GRID):
        for (x, y) in ((i, 0), (i, GRID - 1), (0, i), (GRID - 1, i)):
            px[x, y] = rgb(0x03050C)
        t = i / (GRID - 1)
        px[i, 1] = lerp(rgb(0xE0ECFF), rgb(0xC0D0F0), t)
        px[1, i] = lerp(rgb(0xE0ECFF), rgb(0x404E74), t)
        px[i, GRID - 2] = rgb(0x2A3550)
        px[GRID - 2, i] = lerp(rgb(0x8090B8), rgb(0x2A3550), t)
    for (x, y) in ((3, 3), (GRID - 4, 3), (3, GRID - 4), (GRID - 4, GRID - 4)):
        px[x, y] = rgb(0xE8F0FF)
    # Faixa de varredura discreta.
    for y in range(3, GRID - 3, 2):
        for x in range(2, GRID - 2):
            r, gg, b, a = px[x, y]
            px[x, y] = (int(r * 0.88), int(gg * 0.88), int(b * 0.88), a)
    # Letras: M azul e H vermelho, com contorno escuro e sombra.
    letters = [("M", CHROME), ("H", RED)]
    width = sum(len(g[c][0]) for c, _ in letters) + 1
    x0 = (GRID - width) // 2
    y0 = (GRID - 8) // 2 + 1
    ink = set()
    pos = x0
    for c, stops in letters:
        for ry, row in enumerate(g[c]):
            for rx, ch in enumerate(row):
                if ch == "#":
                    ink.add((pos + rx, y0 + ry, c))
        pos += len(g[c][0]) + 1
    cells = {(x, y) for x, y, _ in ink}
    for (x, y) in cells:  # sombra
        for dx, dy in ((2, 2), (1, 2), (2, 1)):
            q = (x + dx, y + dy)
            if q not in cells and 2 <= q[0] < GRID - 2 and 2 <= q[1] < GRID - 2:
                px[q] = rgb(0x000820)
    for (x, y) in cells:  # contorno
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                q = (x + dx, y + dy)
                if q not in cells:
                    px[q] = rgb(0x050A24)
    for x, y, c in ink:
        stops = CHROME if c == "M" else RED
        px[x, y] = band(stops, y - y0)
    return im


def save(im, path, size):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    im.resize((size, size), Image.NEAREST).save(path)
    print(path)


def main():
    im = draw()
    if len(sys.argv) == 4 and sys.argv[1] == "--png":
        save(im, sys.argv[2], int(sys.argv[3]))
        return
    res = os.path.join(ROOT, "platform", "android", "app", "src", "main", "res")
    for name, size in (("mdpi", 48), ("hdpi", 72), ("xhdpi", 96), ("xxhdpi", 144), ("xxxhdpi", 192)):
        # Tamanhos múltiplos de 24 ficam com o pixel inteiro; 72 = 3x e 48 = 2x.
        save(im, os.path.join(res, "mipmap-" + name, "ic_launcher.png"), size)


if __name__ == "__main__":
    main()

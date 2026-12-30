"""Roda os testes de hardware do ps1-tests no console daqui.

    python -I tests/psx/ps1_tests.py --bin pasta --ref pasta [--exe psx-run]
        [--out pasta] [--only gpu/] [--jobs 8]

O ps1-tests (github.com/JaCzekanski/ps1-tests, MIT) tem programas pequenos que
exercitam cada parte do PlayStation e o resultado de cada um num console de
verdade: o que ele escreveu (psx.log) ou a VRAM no fim (vram.png). Não vem no
repositório: --bin é o tests.zip do release extraído, --ref a fonte.

Escreve, por teste, quantas linhas do log faltam ou quantos pixels da VRAM são
diferentes. Não há aprovado e reprovado: vários testes medem o tempo exato do
barramento, que este console não imita (docs/context/mmx4-motor.md).
"""
import argparse
import concurrent.futures
import difflib
import pathlib
import struct
import subprocess
import sys
import zlib

ROOT = pathlib.Path(__file__).resolve().parents[2]


def png(path):
    """(largura, altura, pixels RGB) de um PNG de 8 bits sem entrelaçamento."""
    data = path.read_bytes()
    pos, idat, plte = 8, b'', None
    while pos < len(data):
        n, kind = struct.unpack_from('>I4s', data, pos)
        body = data[pos + 8:pos + 8 + n]
        if kind == b'IHDR':
            w, h, depth, color = struct.unpack_from('>IIBB', body)
        elif kind == b'PLTE':
            plte = body
        elif kind == b'IDAT':
            idat += body
        pos += 12 + n
    chans = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[color]
    raw, step, bpp = zlib.decompress(idat), (w * chans * depth + 7) // 8, max(1, chans * depth // 8)
    prev, rows = bytearray(step), []
    for y in range(h):
        kind, line = raw[y * (step + 1)], bytearray(raw[y * (step + 1) + 1:(y + 1) * (step + 1)])
        for i in range(step):
            a = line[i - bpp] if i >= bpp else 0
            b, c = prev[i], prev[i - bpp] if i >= bpp else 0
            if kind == 1:
                line[i] = (line[i] + a) & 255
            elif kind == 2:
                line[i] = (line[i] + b) & 255
            elif kind == 3:
                line[i] = (line[i] + (a + b) // 2) & 255
            elif kind == 4:
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        prev = line
        if depth < 8:
            line = bytes(line[x * depth // 8] >> (8 - depth - x * depth % 8) & ((1 << depth) - 1) for x in range(w))
            if color == 0:
                line = bytes(v * 255 // ((1 << depth) - 1) for v in line)
        if color == 3:
            line = b''.join(plte[v * 3:v * 3 + 3] for v in line)
        elif chans == 1:
            line = b''.join(bytes((v, v, v)) for v in line)
        elif chans == 4:
            line = b''.join(line[x:x + 3] for x in range(0, len(line), 4))
        rows.append(bytes(line))
    return w, h, rows


def halves(rows):
    """Os dois bytes de cada palavra da VRAM (o bit 15 não está no PNG)."""
    out = []
    for row in rows:
        words = [row[x] >> 3 | row[x + 1] >> 3 << 5 | row[x + 2] >> 3 << 10 for x in range(0, len(row), 3)]
        out.append(b''.join(bytes((v & 255, v >> 8, 0)) for v in words))
    return out


def run(args, exe):
    name = exe.relative_to(args.bin).as_posix()[:-4]
    folder = args.ref / exe.relative_to(args.bin).parent
    shot = args.out / (name.replace('/', '_') + '.png')
    cmd = [str(args.exe), str(exe), '--frames', str(args.frames), '--vram', f'{args.frames}:{shot}']
    try:
        r = subprocess.run(cmd, capture_output=True, text=True, encoding='utf-8', errors='replace', timeout=100)
    except subprocess.TimeoutExpired:
        return name, 'não terminou em 100 s'
    text = r.stdout + r.stderr
    shot.with_suffix('.log').write_text(text, encoding='utf-8')
    out = []
    log = folder / 'psx.log'
    if log.exists():
        clean = lambda s: [x.strip() for x in s.splitlines() if x.strip() and not x.startswith(('ResetGraph', 'fim:', 'captura'))]
        want, got = clean(log.read_text(encoding='utf-8', errors='replace')), clean(text)
        gone = sum(x[0] == '-' for x in difflib.ndiff(want, got)) if len(want) < 1500 else \
            sum(a != b for a, b in zip(want, got)) + abs(len(want) - len(got))
        out.append(f'log: {gone} de {len(want)} linhas diferentes')
    ref = folder / ('vram.png' if (folder / 'vram.png').exists() else 'vram-24bit.png' if '24bit' in name else 'vram-15bit.png')
    if ref.exists() and shot.exists():
        (w, h, a), (w2, h2, b) = png(ref), png(shot)
        if (w, h) != (w2, h2):
            out.append(f'vram: tamanho {w2}x{h2}, esperado {w}x{h}')
        else:
            close = far = 0
            if '24bit' in name:  # três bytes por pixel: a cor de 15 bits não diz nada
                a, b = halves(a), halves(b)
            else:  # o psx-run põe o bit 15 no bit baixo do vermelho; a foto do console não o tem
                b = [bytes(v & 0xF8 for v in row) for row in b]
            for y in range(h):
                if a[y] == b[y]:
                    continue
                for x in range(w):
                    d = max(abs(a[y][x * 3 + k] - b[y][x * 3 + k]) for k in range(3))
                    close += 0 < d <= 9
                    far += d > 9
            out.append(f'vram: {far} pixels diferentes' + (f', {close} por um tom' if close else ''))
    return name, '; '.join(out) or 'sem referência'


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--bin', type=pathlib.Path, required=True)
    ap.add_argument('--ref', type=pathlib.Path, required=True)
    ap.add_argument('--exe', type=pathlib.Path, default=ROOT / 'build/windows-msvc/Release/psx-run.exe')
    ap.add_argument('--out', type=pathlib.Path, default=ROOT / 'scratch/ps1-tests')
    ap.add_argument('--only', default='')
    ap.add_argument('--frames', type=int, default=600)
    ap.add_argument('--jobs', type=int, default=8)
    args = ap.parse_args()
    sys.stdout.reconfigure(encoding='utf-8')
    for k in ('bin', 'ref', 'exe', 'out'):
        setattr(args, k, getattr(args, k).resolve())
    args.out.mkdir(parents=True, exist_ok=True)
    tests = [t for t in sorted(args.bin.rglob('*.exe'))
             if 'tools' not in t.parts and t.relative_to(args.bin).as_posix().startswith(args.only)]
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        for name, result in pool.map(lambda t: run(args, t), tests):
            print(f'{name}: {result}', flush=True)


if __name__ == '__main__':
    main()

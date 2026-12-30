"""Aplica um patch xdelta (VCDIFF, RFC 3284) num arquivo.

Lê o que o xdelta3 grava: um segmento da origem por janela, soma Adler-32 e
seções comprimidas com LZMA (uma corrente por seção, de ponta a ponta). Quem
aplica o patch no programa é core/mods/vcdiff.c; este serve ao recompilador e
de gabarito para aquele.
"""
import lzma
import mmap
import sys
import zlib


def _code_table():
    t = [((2, 0, 0),)]
    t += [((1, s, 0),) for s in range(18)]
    for m in range(9):
        t += [((3, 0, m),)] + [((3, s, m),) for s in range(4, 19)]
    t += [((1, a, 0), (3, c, m)) for m in range(6) for a in range(1, 5) for c in range(4, 7)]
    t += [((1, a, 0), (3, 4, m)) for m in range(6, 9) for a in range(1, 5)]
    t += [((3, 4, m), (1, 1, 0)) for m in range(9)]
    return t


CODES = _code_table()


class _Reader:
    def __init__(self, data, pos=0):
        self.data, self.pos = data, pos

    def u8(self):
        self.pos += 1
        return self.data[self.pos - 1]

    def number(self):
        v = 0
        while True:
            c = self.u8()
            v = v << 7 | c & 127
            if not c & 128:
                return v

    def take(self, n):
        self.pos += n
        return self.data[self.pos - n:self.pos]


def _section(raw, stream):
    r = _Reader(raw)
    size = r.number()
    out = stream.decompress(raw[r.pos:], size) if size else b''
    while len(out) < size:
        more = stream.decompress(b'', size - len(out))
        if not more:
            raise ValueError('seção comprimida incompleta')
        out += more
    return out


def _window(source, begin, length, data, inst, addr):
    out, near, same, slot = bytearray(), [0] * 4, [0] * 768, 0
    code, where, used = _Reader(inst), _Reader(addr), 0
    while code.pos < len(inst):
        for kind, size, mode in CODES[code.u8()]:
            size = size or code.number()
            if kind == 1:
                out += data[used:used + size]
                used += size
            elif kind == 2:
                out += data[used:used + 1] * size
                used += 1
            else:
                here = length + len(out)
                if mode == 0:
                    a = where.number()
                elif mode == 1:
                    a = here - where.number()
                elif mode < 6:
                    a = near[mode - 2] + where.number()
                else:
                    a = same[(mode - 6) * 256 + where.u8()]
                near[slot], slot = a, (slot + 1) & 3
                same[a % 768] = a
                if a < length:
                    n = min(size, length - a)
                    out += source[begin + a:begin + a + n]
                    a, size = a + n, size - n
                a -= length
                while size:
                    n = min(size, len(out) - a)
                    out += out[a:a + n]
                    size -= n
    return out


def apply(source_path, patch_path, out_path):
    with open(patch_path, 'rb') as f:
        r = _Reader(f.read())
    if r.take(4) != b'\xd6\xc3\xc4\0':
        raise ValueError(f'{patch_path}: não é um xdelta')
    flags = r.u8()
    if flags & 1 and r.u8() != 2:
        raise ValueError('compressão desconhecida no xdelta')
    if flags & 2:
        raise ValueError('xdelta com tabela de códigos própria')
    if flags & 4:
        r.take(r.number())
    streams = [lzma.LZMADecompressor() for _ in range(3)]
    with open(source_path, 'rb') as f, open(out_path, 'wb') as out:
        source = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
        while r.pos < len(r.data):
            kind = r.u8()
            if kind & 2:
                raise ValueError('xdelta que copia do próprio resultado')
            length = begin = 0
            if kind & 1:
                length, begin = r.number(), r.number()
            r.number()
            size, packed = r.number(), r.u8()
            sizes = [r.number() for _ in range(3)]
            check = int.from_bytes(r.take(4), 'big') if kind & 4 else None
            parts = [r.take(n) for n in sizes]
            parts = [_section(p, streams[i]) if packed >> i & 1 else p for i, p in enumerate(parts)]
            made = _window(source, begin, length, *parts)
            if len(made) != size or (check is not None and zlib.adler32(made) != check):
                raise ValueError('o xdelta é de outro arquivo de origem')
            out.write(made)
        source.close()


if __name__ == '__main__':
    apply(*sys.argv[1:4])

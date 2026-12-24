#!/usr/bin/env python3
"""
autogen_ext.py: roda o autogen.py do snesrecomp com extensões do projeto.

  python -I tools/recompiler/autogen_ext.py <rom> <list.txt> <out.c>
         [--extern BBAAAA,...] [--call-width propagate|refuse|off]
         [--wram BBAAAA=BBAAAA:N,...]

--extern: endereços que o código gerado nunca deve seguir com JMP abs.
  O autogen trata `JMP abs` dentro do banco como um goto e copia o código do
  destino para a rotina. Para um ponto de yield ou de saída de tarefa isso
  arrastaria o escalonador inteiro (que troca de pilha) para dentro da rotina.
  Com --extern, um JMP para esses endereços vira chamada de cauda pela tabela
  de despacho (como um JML), e o tratador do backend de tarefas assume dali.

--call-width: M/X depois de JSR/JSL (padrão: propagate).
  O decode do autogen continua o chamador depois de uma chamada com o M/X de
  antes dela. Uma rotina que volta com outro M/X (ex.: $82:833E do X1 faz
  REP #$30 e só SEP #$20 antes do RTL, devolvendo X em 16 bits) faz o código
  gerado do chamador ler, transferir e empilhar com a largura errada.
    propagate: analisa o alvo de cada chamada direta e continua o chamador com
               o M/X em que o alvo retorna (se o alvo retorna em larguras
               diferentes conforme o caminho, o chamador é recusado);
    refuse:    recusa o chamador quando o alvo retorna com outro M/X;
    off:       comportamento original do autogen.
  Alvos que não dá para analisar (pilha manipulada, salto indireto, RTI,
  pontos de --extern) continuam supondo M/X preservado.

--wram: blocos de código que o jogo copia da ROM para a WRAM no boot e roda
  de lá (destino=origem:tamanho, em hexadecimal). O decode lê a origem. Fora
  dos blocos, código na WRAM não é analisado nem gerado. O X2 faz isso com o
  NMI e com a espera do Cx4, que ocupa o barramento da ROM.

O autogen.py fica intocado (submódulo fixado); a extensão troca funções dele
em tempo de execução. propagate usa uma cópia adaptada de autogen.decode:
  snesrecomp, tools/autogen.py. Copyright (c) 2026 sp00nznet. Licença MIT
  (texto em third_party/snesrecomp/LICENSE).
"""
import os
import sys

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(REPO, "third_party", "snesrecomp", "tools"))
import autogen  # noqa: E402

STATS = {"unknown_callees": set(), "changed_calls": 0}
WRAM = []  # (destino, origem, tamanho)


def parse_wram(text):
    """"7E2000=088000:5DE,..." -> [(destino, origem, tamanho)]"""
    out = []
    for item in text.split(","):
        if item:
            target, rest = item.split("=")
            source, size = rest.split(":")
            out.append((int(target, 16), int(source, 16), int(size, 16)))
    return out


def wram_source(addr):
    """Endereço da ROM de onde veio o código em addr (WRAM), ou None."""
    for target, source, size in WRAM:
        if target <= addr < target + size:
            return source + addr - target
    return None


def has_code(addr):
    """Dá para ler o código em addr: ROM (LoROM) ou bloco de --wram?"""
    if (addr >> 16) in (0x7E, 0x7F):
        return wram_source(addr) is not None
    return bool(addr & 0x8000)


def install_wram(blocks, modules):
    """Troca o rom_read dos módulos por um que segue os blocos de --wram."""
    WRAM[:] = blocks
    original = autogen.rom_read

    def rom_read(data, bank, addr):
        if bank in (0x7E, 0x7F):
            source = wram_source((bank << 16) | addr)
            return original(data, source >> 16, source & 0xFFFF) if source is not None else 0
        return original(data, bank, addr)

    for module in modules:
        module.rom_read = rom_read
    return rom_read


def install_extern(addresses):
    original = autogen.decode_one

    def decode_one(data, bank, pc, m8, x8):
        ins = original(data, bank, pc, m8, x8)
        if ins["name"] == "JMP" and ins["mode"] == "abs":
            target = (bank << 16) | ins["val"]
            if target in addresses:
                ins["name"], ins["mode"], ins["val"] = "JML", "long", target
        return ins

    autogen.decode_one = decode_one


def _p(w):
    return (0x20 if w[0] else 0) | (0x10 if w[1] else 0)


def _call_target(ins, bank):
    if ins["name"] == "JSR" and ins["mode"] == "abs":
        return (bank << 16) | ins["val"]
    if ins["name"] == "JSL" and ins["mode"] == "long":
        return ins["val"]
    return None


def install_call_width(extern, mode):
    original_decode = autogen.decode
    memo = {}       # (alvo, m8, x8) -> frozenset de (m8, x8) na volta, ou None
    active = set()  # chaves em análise (recursão)

    def exit_widths(target, m8, x8, chain=0):
        """Larguras (m8, x8) com que `target`, entrado com m8/x8, devolve o
        controle a quem o chamou. None quando não dá para saber."""
        key = (target, m8, x8)
        if key in memo:
            return memo[key]
        if target in extern or key in active or chain > 16 or not has_code(target):
            return None
        active.add(key)
        result = set()
        try:
            insns, _ = autogen.decode(DATA[0], target >> 16, target & 0xFFFF, _p((m8, x8)))
        except autogen.Unsupported:
            result = None
        else:
            for ins in insns.values():
                name, imode = ins["name"], ins["mode"]
                if name in ("RTS", "RTL"):
                    result.add((ins["m8"], ins["x8"]))
                elif name == "RTI" or name in ("JML", "JMP") and imode in ("ind", "abxi", "indl"):
                    result = None
                    break
                elif name == "JML" and imode == "long":
                    sub = exit_widths(ins["val"], ins["m8"], ins["x8"], chain + 1)
                    if sub is None:
                        result = None
                        break
                    result |= sub
        finally:
            active.discard(key)
        result = frozenset(result) if result else None
        memo[key] = result
        return result

    def after_call(ins, bank, m8, x8):
        """Larguras com que o chamador continua depois de `ins` (JSR/JSL)."""
        target = _call_target(ins, bank)
        if target is None:
            return {(m8, x8)}
        widths = exit_widths(target, m8, x8)
        if widths is None:
            STATS["unknown_callees"].add(target)
            return {(m8, x8)}
        if widths != {(m8, x8)}:
            STATS["changed_calls"] += 1
            if mode == "refuse":
                raise autogen.Unsupported(
                    f"call to ${target:06X} at ${bank:02X}:{ins['pc']:04X} returns with "
                    f"M/X {', '.join(f'${_p(w):02X}' for w in sorted(widths))} "
                    f"(called with ${_p((m8, x8)):02X})")
            if len(widths) > 1:
                raise autogen.Unsupported(
                    f"call to ${target:06X} at ${bank:02X}:{ins['pc']:04X} returns with "
                    f"M/X {', '.join(f'${_p(w):02X}' for w in sorted(widths))} depending on the path")
        return widths

    # Cópia adaptada de autogen.decode (MIT, ver o cabeçalho). Única mudança:
    # depois de JSR/JSL, o caminho continua com as larguras de after_call().
    def decode(data, bank, addr, P, limit=6000):
        Unsupported = autogen.Unsupported
        insns, labels = {}, set()
        work = [(addr, bool(P & 0x20), bool(P & 0x10), (), 0, None, None)]
        while work:
            pc, m8, x8, phps, depth, asym, carry = work.pop()
            state = (m8, x8, phps, depth)
            if pc in insns:
                if insns[pc]["state"] != state:
                    raise Unsupported(f"${bank:02X}:{pc:04X} reached with two different M/X/stack states")
                continue
            if len(insns) >= limit:
                raise Unsupported("too large")
            ins = autogen.decode_one(data, bank, pc, m8, x8)
            ins.update(state=state, m8=m8, x8=x8, depth=depth)
            insns[pc] = ins
            name, nxt = ins["name"], (pc + ins["total"]) & 0xFFFF
            if name in autogen.REFUSE:
                raise Unsupported(f"{name} at ${bank:02X}:{pc:04X}")
            if name in autogen.RETURNS:
                if depth != 0:
                    raise Unsupported(f"{name} at ${pc:04X} with {depth} bytes still pushed")
                continue
            if name in ("JML", "JMP") and ins["mode"] in ("long", "ind", "abxi", "indl"):
                if depth != 0:
                    raise Unsupported(f"tail jump at ${pc:04X} with {depth} bytes pushed")
                continue
            nm, nx, nphps, nd = m8, x8, phps, depth + autogen.push_size(ins, m8, x8)
            nasym, ncarry = asym, None
            if name == "TSC":
                nasym = depth
            elif name in ("SEC", "CLC"):
                ncarry = name == "SEC"
            elif name in ("SBC", "ADC") and ins["mode"] == "immA" and not m8 and asym is not None and \
                    carry == (name == "SBC"):
                nasym = asym + ins["val"] if name == "SBC" else asym - ins["val"]
            elif name == "TCS":
                if asym is None:
                    raise Unsupported(f"TCS at ${pc:04X} with an unknown stack value")
                nd = asym
            elif name in autogen.A_WRITERS or name in ("SBC", "ADC"):
                nasym = None
            if nd < 0:
                raise Unsupported(f"{name} at ${pc:04X} pulls below the entry stack (return-address trick)")
            if name == "REP":
                nm, nx = m8 and not (ins["val"] & 0x20), x8 and not (ins["val"] & 0x10)
            elif name == "SEP":
                nm, nx = m8 or bool(ins["val"] & 0x20), x8 or bool(ins["val"] & 0x10)
            elif name == "PHP":
                nphps = phps + ((m8, x8),)
            elif name == "PLP":
                if not phps:
                    raise Unsupported(f"PLP at ${pc:04X} without a matching PHP")
                (nm, nx), nphps = phps[-1], phps[:-1]
            if name == "JMP" and ins["mode"] == "abs":
                labels.add(ins["val"])
                work.append((ins["val"], nm, nx, nphps, nd, nasym, ncarry))
            elif name in ("BRA", "BRL"):
                labels.add(ins["target"])
                work.append((ins["target"], nm, nx, nphps, nd, nasym, ncarry))
            elif name in autogen.BRANCH:
                labels.add(ins["target"])
                work.append((ins["target"], nm, nx, nphps, nd, nasym, ncarry))
                work.append((nxt, nm, nx, nphps, nd, nasym, ncarry))
            elif name in ("JSR", "JSL"):
                for cm, cx in after_call(ins, bank, nm, nx):
                    work.append((nxt, cm, cx, nphps, nd, nasym, ncarry))
            else:
                work.append((nxt, nm, nx, nphps, nd, nasym, ncarry))
        return insns, labels

    if mode in ("propagate", "refuse"):
        autogen.decode = decode
    else:
        autogen.decode = original_decode

    # A análise dos alvos precisa dos bytes da ROM; o main do autogen não os
    # expõe, então eles são guardados quando ele chama detect_mapping.
    original_detect = autogen.detect_mapping

    def detect_mapping(data):
        DATA[0] = data
        return original_detect(data)

    autogen.detect_mapping = detect_mapping
    return exit_widths


DATA = [None]


def exit_width_analyzer(data, extern=frozenset()):
    """Para outras ferramentas (build_gen): devolve exit_widths(alvo, m8, x8),
    o conjunto de larguras com que o alvo volta, ou None quando não dá para saber.
    Instala as extensões no módulo autogen deste processo."""
    install_extern(set(extern))
    exit_widths = install_call_width(set(extern), "propagate")
    DATA[0] = data
    return exit_widths


def main():
    args = sys.argv[1:]
    extern = set()
    if "--extern" in args:
        i = args.index("--extern")
        extern = {int(a, 16) for a in args[i + 1].split(",") if a}
        del args[i:i + 2]
    mode = "propagate"
    if "--call-width" in args:
        i = args.index("--call-width")
        mode = args[i + 1]
        del args[i:i + 2]
        if mode not in ("propagate", "refuse", "off"):
            print(f"--call-width: modo desconhecido {mode!r}")
            return 2
    if "--wram" in args:
        i = args.index("--wram")
        install_wram(parse_wram(args[i + 1]), [autogen])
        del args[i:i + 2]
    install_extern(extern)
    if mode != "off":
        install_call_width(extern, mode)
    sys.argv = [autogen.__file__] + args
    rc = autogen.main()
    if mode != "off":
        print(f"autogen_ext: call-width={mode}: {STATS['changed_calls']} chamadas voltam com outro M/X; "
              f"{len(STATS['unknown_callees'])} alvos sem análise (supostos preservados)")
    return rc


if __name__ == "__main__":
    sys.exit(main())

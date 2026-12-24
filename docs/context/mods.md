# Mods: músicas MSU-1 e traduções

Estado em 15/12/2026. Código comum em core/mods (patch.c: IPS e BPS; mods.c:
leitura e instalação da pasta), uso em backends/snes/app/snes_app.c, igual
nos dois jogos (pastas `mods/mmx1` e `mods/mmx2`). O projeto
não traz nenhum mod: o usuário instala os seus.

## Pasta

`<dados do usuário>/mods/<jogo>/` (X1: `mods/mmx1`, X2: `mods/mmx2`, X3: `mods/mmx3`). No Windows os dados ficam
em `%APPDATA%\maverick-hub\`; no Android, em `Android/data/org.maverickhub.app/files/`
(dá para abrir pelo USB). `mmx1.mods.dir` troca a pasta (testes).

Cada item da pasta é um mod:

- **Música**: uma pasta com faixas MSU-1 `<prefixo>-<n>.pcm`, nela ou numa
  subpasta (zips costumam ter uma pasta dentro). O prefixo é o mais comum
  entre os nomes; não precisa renomear o pacote.
- **Patch** (tradução, hack): um `.ips` ou `.bps` solto na pasta de mods ou
  dentro da pasta de um mod (até uma subpasta). O conteúdo é conferido
  ("PATCH" ou "BPS1"), não só a extensão.

Uma pasta com faixas e patch aparece nas duas listas. O id gravado nas opções
é o caminho relativo (`Pacote`, `trad.ips`, `Pacote/trad.bps`).

## Menu

Opções do jogo > Mods:

- **Músicas** (`mmx1.mods.music`): Original ou um pacote. Muda na próxima
  música. A pasta antiga `msu1/mmx1` aparece como "Pasta msu1" se tiver faixas
  (e a opção antiga `mmx1.msu1 = on` vale enquanto não houver escolha nova).
- **Tradução** (`mmx1.mods.patch`): Original ou um patch. Vale ao abrir o jogo.
- **Instalar mod** (só nas opções do hub): no Android abre o seletor de
  arquivos; no desktop pede para arrastar a pasta ou o patch para a janela.
  Arrastar funciona também sem o menu aberto. O mod instalado já fica
  escolhido.
- **Instalar mod de uma pasta** (só no Android): abre o seletor de pastas do
  sistema, para pacotes que já estão descompactados no aparelho.
- **Abrir pasta de mods** (só no desktop).

## Instalação

- Android (HubActivity.java): o arquivo escolhido é identificado pelo começo.
  Um zip é extraído para `<pasta externa>/import/<nome do zip>` (recusa
  caminhos que saiam da pasta; até 4 GiB); um patch vai para
  `import/<nome original>`; o resto é tratado como ROM, como antes. O código
  nativo recebe o caminho como arquivo solto, move para a pasta de mods
  (mesmo disco) e apaga `import`.
- Android, pasta (`pickFolder`, ACTION_OPEN_DOCUMENT_TREE): os arquivos
  `.pcm`, `.msu`, `.ips` e `.bps` da pasta e de até 3 níveis de subpastas são
  copiados para `import/<nome da pasta>` (até 4 GiB), mantendo as subpastas, e
  seguem o caminho do zip. ROMs, textos e o resto ficam de fora. O Android não
  deixa escolher a raiz do armazenamento nem a raiz de Download, só pastas
  dentro delas. Conferido no emulador (Android 14) com um pacote de teste em
  Download/PacoteTeste.
- Desktop: pasta ou patch arrastado é copiado (zip não: extraia antes).
- Nome repetido ganha " (2)", " (3)"...

## Patch na ROM

Ao jogar com uma tradução escolhida, o hub lê a ROM já conferida (SHA-256 da
USA Rev 1), aplica o patch na memória e grava `<dados>/mmx1-mod.sfc`, que é a
ROM carregada. Erro (patch corrompido, feito para outra versão, arquivo
sumido) fica no hub como recado, sem abrir o jogo; pela linha de comando, o
programa sai com a mensagem.

- **BPS** traz o CRC32 da ROM de origem e do resultado: patch para outra
  versão é recusado ("patch feito para outra versão da ROM").
- **IPS** não traz nada disso. Muitas traduções antigas são para a v1.0 (sem
  "Rev 1"); aplicadas na Rev 1 podem quebrar o jogo. Patches IPS para ROM com
  header de copiador: aplicados com 512 bytes de desconto quando o nome do
  arquivo fala em "header" (e não em "headerless", "no header"...).
- Com patch, a recompilação fica desligada (o código gerado é da ROM
  original); tudo roda interpretado, como é o padrão do app.
- Os ganchos das melhorias (widescreen, MSU-1, dificuldade) ficam em
  endereços fixos da Rev 1. Uma tradução que mexa no código desses pontos pode
  desligá-los ou quebrar o jogo; traduções normalmente só mudam textos e
  fontes.

## Conferido

- test_mods (ctest): IPS (com repetição, crescendo a ROM, com header,
  truncado), BPS (as quatro ações, origem errada, patch corrompido), leitura
  da pasta e instalação.
- Com a ROM real: um IPS e um BPS que mudam a vida máxima inicial
  (`LDA #$10; STA $1F9A` em $14FE do arquivo) para 8: `MMX_OBJ_TRACE` mostra
  `vidaX 32 8` em vez de `32 16`. BPS feito para outra ROM recusado.
- Pacote de música numa subpasta com prefixo diferente (`pack-17.pcm`):
  descoberto e tocado.

## Falta

- Testar com um pacote MSU-1 completo de verdade e com uma tradução publicada.
- Zip no desktop.

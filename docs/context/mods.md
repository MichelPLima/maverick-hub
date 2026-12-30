# Mods: músicas MSU-1 e traduções

Estado em 30/12/2026. Código comum em core/mods (patch.c: IPS e BPS; ppf.c: PPF;
vcdiff.c e lzma2.c: xdelta; mods.c: leitura e instalação da pasta), uso em
backends/snes/app/snes_app.c e backends/psx/app/psx_app.c. O projeto não traz nenhum
mod: o usuário instala os seus.

O que se segue vale para o X1, o X2 e o X3. O X4 e o X5 são discos e têm a sua parte
em "Jogos em disco".

## Pasta

`<dados do usuário>/mods/<jogo>/` (X1: `mods/mmx1`, X2: `mods/mmx2`, e assim por diante). No Windows os dados ficam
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
  `.pcm`, `.msu`, `.ips`, `.bps`, `.ppf` e `.xdelta` da pasta e de até 3 níveis de subpastas são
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

## Jogos em disco (X4 e X5)

A imagem passa de 500 MB: não dá para fazer uma cópia mudada dela, como nas ROMs. O
patch fica por cima do que é lido do disco (`psx_disc_patch`): cada setor passa
por ele ao entrar no cache, e o arquivo do usuário não é tocado.

- **Formatos**: PPF 1, 2 e 3 (core/mods/ppf.c), o usual das traduções de
  PlayStation, e xdelta (`.xdelta`, `.xdelta3`; core/mods/vcdiff.c), o dos mods
  grandes. Solto, numa pasta ou num .zip (no Android). Os do SNES só aceitam .ips e
  .bps: um arquivo do tipo errado não aparece na lista. Um `.7z` não é aberto:
  extraia o xdelta de dentro dele antes. Um .bin já mudado é recusado na
  conferência do disco; o que se instala é o patch, sobre o disco original.
- **xdelta**: ele descreve o disco inteiro e não dá para aplicar só no setor lido.
  Na primeira vez o hub monta o disco modificado e guarda, em
  `<dados do usuário>/cache/<jogo>.disc`, só os setores que mudaram. O arquivo é
  refeito quando o patch muda e pode ser apagado à vontade.
- **Versão errada**: o PPF 2 e o 3 trazem um pedaço do disco original, e o hub o
  compara antes de abrir o jogo. O PPF 1 não traz nada; aí só o tamanho é
  conferido. O xdelta traz a soma de cada parte do resultado, e uma que não bata
  recusa o mod.
- **Código recompilado continua ligado.** Cada rotina gerada leva o CRC-32 dos
  trechos que traduz (`psx_gen_check`). Com o executável já na RAM, as rotinas que
  o patch mudou, e os ganchos nelas, saem da tabela e rodam no interpretador; as
  outras seguem nativas. Uma melhoria cujo gancho caiu não age.
- **Músicas**: não há pacotes MSU-1 para esses jogos.
- `psx-run --patch arquivo` faz o mesmo fora do hub.

Conferido no X4, em 29/12/2026, com patches de teste feitos na hora: certo, de outra
versão, com desfazer e com rodapé; as 24 entradas de fase com um patch que muda
duas rotinas, 0 divergências; instalação pelo seletor do Android. Falta uma
tradução publicada de verdade.

### Mega Man X5 Tweaks

O mod do acediez (loja dele no Ko-fi) é o primeiro mod publicado que roda aqui, e o X5
foi feito para funcionar com ele e sem ele. Testado com a 1.0 RC3, de 26/12/2026.

1. Extraia o `.7z` do mod.
2. Arraste o `.xdelta` para a janela do hub com o X5 escolhido, ou copie-o para
   `mods/mmx5`. No Android, use Instalar mod.
3. Em Opções do jogo > Mods > Tradução ou mod, escolha o arquivo (arrastado ou
   instalado pelo app, ele já vem escolhido). O disco original
   (*Mega Man X5 (USA)*) continua sendo o escolhido no hub.

O código recompilado do X5 é gerado com o do mod junto (docs/build.md, seção 6), e todas
as melhorias do hub foram conferidas com ele. Uma versão nova do mod roda sem gerar nada
de novo: o que ela mudar vai para o interpretador. O que o mod muda no jogo, e o que as
melhorias tiveram que levar em conta, está em docs/context/mmx5-motor.md.

O disco montado aqui a partir do xdelta tem o mesmo SHA-256 do que o xdelta3 monta.

## Conferido

- test_mods (ctest): IPS (com repetição, crescendo a ROM, com header,
  truncado), BPS (as quatro ações, origem errada, patch corrompido), PPF, xdelta, leitura
  da pasta e instalação.
- Com a ROM real: um IPS e um BPS que mudam a vida máxima inicial
  (`LDA #$10; STA $1F9A` em $14FE do arquivo) para 8: `MMX_OBJ_TRACE` mostra
  `vidaX 32 8` em vez de `32 16`. BPS feito para outra ROM recusado.
- Pacote de música numa subpasta com prefixo diferente (`pack-17.pcm`):
  descoberto e tocado.

## Falta

- Testar com um pacote MSU-1 completo de verdade e com uma tradução publicada.
- Zip no desktop.

# X1: widescreen

Estado em 15/12/2026. Opção `mmx1.widescreen = on` (padrão off). Com janela,
a margem de cada lado sai da proporção da janela (até 96 pixels; uma janela
16:9 de 896 de altura dá 71). `mmx1.widescreen.extra = n` fixa a margem; sem
janela (headless) o padrão é 64. Ao ligar numa janela estreita, a janela
passa para 16:9; com o widescreen ligado, a janela já abre em 16:9.

## Duas partes

1. **PPU largo** (backends/snes/lakesnes/ppu.c, fork do ppu.c do LakeSnes,
   MIT). Cada linha também é desenhada de x = -E a 256 + E - 1 numa imagem à
   parte. A imagem de 256, o estado da PPU e os save states ficam iguais aos do
   original. Planos de fundo seguem a rolagem; sprites usam o X de 9 bits
   (256..256+E-1 é a borda direita; 512-E..511 a esquerda), sem limite de
   sprites por linha nas bordas; janelas valem como na coluna 0 ou 255. O CMake
   troca o ppu.c da biblioteca lakesnes_hw pelo fork.
2. **Ganchos do X1** (games/mmx1/src/mmx1_wide.c), porque o jogo só prepara
   cenário e objetos para 256 pixels.

## Ganchos

Os endereços são da ROM USA Rev 1. Todas as rotinas que os contêm estão em
`[recomp.exclude]` do recomp.toml, porque gancho só vale na CPU emulada.

| Onde | Rotina | O que o original faz | Com widescreen |
|---|---|---|---|
| $80B625 / $80B636 | $80B620 | coluna nova do tilemap (16 px) em câmera ou câmera+256, ao cruzar 8 px | desloca E (arredondado para 16) para fora |
| $80B668 / $80B66F | $80B668 | linha nova do tilemap: 18 metatiles (288 px) a partir de x = $00 | roda de novo começando E antes e terminando E depois da tela (o RTS em $80B66F volta para $80B668) |
| $80B667 | $80B660 | RTS do carregador de coluna | fila de colunas extras (margem nova) |
| $80B5ED | $80B5D0 e $80B5DE | "a câmera cruzou uma coluna?" | ao ligar ou alargar, carrega a margem inteira (um lado por quadro) e volta para $80B5F2 |
| $80DDC0 | $80DDB4 | "objeto na tela?": x - câmera + 32 < 320 | aceita até E a mais de cada lado |
| $80D7AB | $80D76A | peça de sprite descartada se x + 16 >= $10F | aceita de -16-E a 255+E; fora disso desvia para SEC/RTS em $808B15 |

As camadas: $1FA1 = endereço do tilemap em carga ($5000 BG1, $5800 BG2),
$1FA3/$1FA5 = câmera dela, preenchidos por $80BA53 (BG1) e $80BA8A (BG2). A
câmera do BG1 é $1E4D/$1E50 (anterior em $1E6A/$1E6C); a do BG2, $1E8D/$1E90.
Os dois tilemaps têm 64x32 tiles (512 px), então a faixa carregada (até
256 + 2 x 96 + 32) cabe sem sobrescrever o que está na tela. Os limites da
câmera de cada sala ficam em $1E56/$1E58 (rotina da câmera em $80DDDB).

## Surgimento de inimigos (sem gancho)

$80DC36 cria os inimigos da coluna de 32 px que entra na borda (câmera ou
câmera + 256; na rolagem vertical, 10 colunas a partir de câmera - 32), pela
lista da fase em $7EF800 (entradas de 5 bytes; o primeiro byte marca "já
surgiu" e volta a 0 quando o objeto some). Houve ganchos que deslocavam essas
colunas E pixels para fora (arredondado para 32). Foram retirados em
15/12/2026: as rotinas dos inimigos têm checagens próprias de "na tela" com o
limite original, então o inimigo nascia longe, se apagava e a coluna dele já
tinha passado; a fase de introdução ficava sem inimigos e a abelha
(Bee Blader) invisível. Agora os inimigos surgem na borda original (dentro da
margem, a até E pixels da beira) e o gancho de $80DDC0 só os mantém vivos na
margem.

## Efeitos no jogo

- O jogo muda (objetos ficam vivos na margem), e os trajetos gravados (pads)
  deixam de valer. A comparação por quadro e os trajetos de regressão rodam
  com o widescreen desligado.
- Antes do início da fase (câmera presa em 0) a margem esquerda fica preta: é
  fora do mapa.
- O DMA do tilemap por quadro cresce (até 3 linhas em vez de 1 na rolagem
  vertical) e o OAM enche mais cedo em cenas cheias.

## Tarja além dos limites da câmera

$1E56 e $1E58 são o mínimo e o máximo da câmera X do BG1 na sala (a rotina
$80E0DE prende $1E4D entre eles a cada quadro); $1E5A e $1E5C, os de Y. O
original nunca mostra o que fica antes de min nem depois de max + 256, e lá o
mapa pode ter qualquer coisa (a sala ao lado, lixo). Com
`mmx1.widescreen.bars = on` (o padrão quando o widescreen está ligado), a
parte da margem que passa desses limites fica preta (`mmx1_wide_bars` calcula,
`snes_frame_mask_wide` pinta na imagem larga do quadro e nas de 120 fps). Os
pixels das barras da HUD, levadas às bordas (docs/context/mmx1-hud.md), ficam
por cima da tarja: o fork do PPU marca, nas margens, os pixels de sprites
escolhidos em `ppu_wide_set_keep`. Nas salas de chefe, com min = max, a tela
fica com 256 pixels de imagem e a HUD nas bordas.

A câmera usada é a da linha 1 do quadro desenhado (`ppu_wide_frame_scroll`,
gravada pelo fork do PPU). A rolagem da PPU tem 10 bits; os bits de cima vêm
de $00B4 (a câmera que o NMI manda para o BG1), escolhendo o valor mais perto.
Se a câmera está fora dos limites, a tela não é de fase (transições, morte) e
não há tarja.

Fora do jogo propriamente dito as margens ficam pretas inteiras, com ou sem
`mmx1.widescreen.bars`: $00D1 vale 0 no título e nos menus e 2 da seleção de
fases em diante; com ele em 2, $00D2 vale 0 na seleção, 2 na apresentação do
chefe e 4 jogando. Sem $00D1 = 2 e $00D2 = 4, as telas são de 256 pixels e o
resto do tilemap só repete (a tela de computador do começo aparecia duplicada
nas bordas) ou tem lixo.

Com a câmera presa num ponto só (min = max: a trava da abelha na introdução,
salas de chefe), não há tarja dos limites, porque o mapa continua dos lados;
só o que fica antes de x = 0 do mapa é preto.

Na fase de introdução: até o quadro 1790 os limites são 0 (telas de título),
depois 0 a 6912 com Y preso em 256; numa transição perto do 5890, 1025 a 1541
com a câmera em 0.

## Falta

- Tarja das salas travadas: feita, mas só vista no começo da fase de
  introdução (lá os limites vão de 0 a 6912 e a câmera nunca trava). Falta ver
  numa sala de chefe de verdade.
- Testar em todas as fases (água, chuva de Storm Eagle, chefes, Sigma) e o
  modo 7 da abertura.
- Outras checagens de "na tela" espalhadas pelos objetos (ex.: $828073,
  $83894D) ainda usam a largura original.

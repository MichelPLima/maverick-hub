# X1: sprites sem limite

Estado em 17/12/2026. Opção `video.sprite_unlimited` (menu Melhorias >
Sprites sem limite), padrão off.

## O limite

A PPU do SNES desenha, em cada linha, no máximo 32 sprites e 34 pedaços de
8 pixels (tiles). O que passa disso some naquela linha: aparecem linhas
faltando no meio de um sprite. A PPU avisa nas flags de $213E (bit 6 mais de
32 sprites, bit 7 mais de 34 tiles).

## Na PPU (fork do LakeSnes)

Quinta mudança do ppu.c (ver o cabeçalho): com `ppu_sprite_limit_set(false)`
(`snes_frame_set_sprite_limit` no backend), `ppu_evaluateSprites` junta até
os 128 sprites que tocam a linha e desenha todos, na mesma ordem de
prioridade. As flags continuam calculadas como no original (rangeOver no 33º
sprite; timeOver se os tiles dos 32 primeiros passam de 34), então o jogo lê o
mesmo valor. As margens do widescreen já eram desenhadas sem limite. O quadro
do meio do 120 fps usa a mesma regra.

## O X1 usa o limite de propósito?

Não nos trechos olhados. Com `MMX_SPRITE_LOG=1` (docs/build.md), os quadros
em que alguma linha passou do limite:

- começo da fase do Launch Octopus (trajeto stage1): 117 quadros, em
  4356-4420, 5676-5772, 6045-6047, 6888-6892, 6995-7090 e 7368 (X na água,
  tiros, inimigos no mar);
- intro (intro_full): 2264-2272 (caminhões na estrada);
- checkpoint 2 do Chill Penguin (sala do chefe): 6630-6631;
- primeira fase da Sigma (estado sigma1_4650): 6371-6381;
- nas outras sete fases (começo até o quadro 7540) e nos outros checkpoints de
  scratch/states, nenhum.

Comparando as capturas com e sem limite nesses quadros, o que volta são
pedaços de sprite que tinham sumido: linhas do tiro do buster e do peito do X
(Launch Octopus, 4380: 26 pixels), pedaços dos caminhões da intro (11), de um
inimigo na Sigma (10) e do chefe na sala do Penguin (4). Em 5700 e 7020 a flag
acende mas a imagem é igual (os tiles cortados eram transparentes). Nada que o
jogo esconda de propósito (máscara de sprites, por exemplo). Não foram vistas
as salas dos chefes que não estão nos estados, a Sigma depois do começo e os
créditos.

## Conferido (17/12/2026, desktop)

- O jogo não muda: fase 1 do 3114 ao 7540 (onde o limite mais aparece), sem
  contra com a opção (e com o 120 fps junto): 177 dumps de RAM e save state
  iguais.

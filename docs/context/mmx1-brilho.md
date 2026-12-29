# X1: brilho, aura da carga e rastro do dash

Estado em 17/12/2026. Opções do menu Aprimoramentos visuais (seção feita para
juntar as opções de "remaster"), todas com padrão off:

- `mmx1.visual.glow`, Brilho dos tiros: off (Desligado), soft (Suave, força
  0,6), normal (1,0) e strong (Forte, 1,6);
- `mmx1.visual.glow_world`, Brilho dos inimigos: tiros dos inimigos,
  explosões e itens (ver "Objetos");
- `mmx1.visual.charge_aura`, Aura da carga;
- `mmx1.visual.dash_trail`, Rastro do dash;
- `mmx1.visual.scene_light`, Luz no cenário (ver "Luz no cenário");
- `mmx1.visual.glow_scenery`, Cenário que brilha (ver "Cenário que brilha");
- `mmx1.visual.depth`, Profundidade (ver "Profundidade");
- `mmx1.visual.x_shadow`, Sombra do X (ver "Sombra do X", 18/12/2026).

Com o brilho dos tiros desligado, o dos inimigos e a aura usam a força Normal.
A opção de cores (`video.color`, menu Vídeo > Cores) é do core e fica no fim
deste arquivo.

Os tiros do X brilham com a própria cor, com um halo em volta e um rastro
curto que some em uns 7 quadros. As faíscas da carga do buster também
brilham (sem rastro). Só muda a apresentação: os ganchos só leem a RAM e a
imagem do jogo (`--shot`) não muda.

Desde 24/12/2026 o código é comum aos jogos do SNES (games/common/mmx_glow.c), e
desde 29/12/2026 as contas (cor da luz, rastro, fontes da sombra, névoa) ficam em
core/video/glow_fx.c, para o X4 usar as mesmas. O que é de cada pixel no X4 está em
docs/context/mmx4-motor.md, "Aprimoramentos visuais". O
mmx1_glow.c ficou com as filas e os tipos de objetos do X1. Os do X2 estão em
docs/context/mmx2-motor.md, "Objetos".

## O que brilha

- Tiros do X: fila em $1228, 8 vagas de $40 bytes (tipos em
  docs/ai/estado-atual.md, "Descobertas sobre o X1"). Todas as armas. O
  Storm Tornado só é desenhado em quadros alternados (o próprio jogo pula a
  inscrição dele na lista de desenho quando o contador $0B9C é ímpar); o
  brilho dele não pisca por causa dos fantasmas (abaixo).
- Faíscas da carga do buster: objeto $0C98, que só existe durante a carga.
- Só durante a fase ($00D1 = 2 com $00D2 = 4, ou $00D1 = 128 na demonstração)
  e sem a tela de pausa ($1F24 = 0). Fora disso a fila $1228 pode ter outros
  objetos.

- Com "Brilho dos inimigos": os objetos da tabela em "Objetos".

A luz no cenário foi feita em 17/12/2026 e a sombra projetada do X, que
também estava na prévia, em 18/12/2026 (seções próprias).

## Objetos

Levantados com `MMX_GLOW_LOG` e `MMX_GLOW_OBJS` (docs/build.md) na fase de
introdução e no começo das oito fases (trajetos stage1 a stage8), olhando cada
tipo aceso sozinho. Todos com +0 vivo, +5 x e +8 y (16 bits, no mapa) e +$0A
tipo.

| Objeto | O que é | Brilha (com "Brilho dos inimigos") |
|---|---|---|
| $0BA8, $0C38, $0C58, $0C78 | o X: cabeça, tronco e braços, uma peça pequena, pernas (desenhados em todo quadro, com ou sem armadura; não são a HUD) | não; é o que a aura e o rastro usam |
| $0C98 | faíscas da carga | com "Brilho dos tiros" |
| $1228, 8 x $40 | tiros do X | com "Brilho dos tiros" |
| $1428, 8 x $40 | tiros dos inimigos. Vistos: 03 e 0E bolas de energia, 05 faíscas azuis, 0B explosão, 13 laser, 0C (Launch Octopus, não identificado); 08 barris/troncos (não são tiros), 22 pedra ou bola de neve, 25 paraquedas-bomba | todos menos 08, 22 e 25 |
| $1628, 16 x $30 (fila 0) | itens e outros: 01 cápsula de energia grande, 05 sub-tanque, 0B coração (docs/context/mmx1-widescreen.md); 0E plataformas voadoras; 02 não identificado | só 01, 05 e 0B |
| $1928, 31 x $20 | efeitos e cenário: 01 faísca amarela, 02 explosão, 0B estouro; 03 folhas, 09 e 0E fumaça, 0A objeto do túnel, 0C respingo, 10 fumaça do míssil e poeira, 18 bolhas?, 21 veículos da estrada, 28, 2B e 31 não identificados | só 01, 02 e 0B |

Tipos de chefes e das fases da Sigma não foram levantados: um tiro de chefe na
fila $1428 brilha (a não ser que use um dos três tipos de fora); um efeito novo
na $1928 não brilha até entrar na lista (`category` em mmx1_glow.c).

Estado do X: +2 é o estado (4 andando, 6 no ar, $0E na parede, $14 dash) e
+$1C a velocidade x (16 bits com sinal: $178 andando, $375 no dash, que
continua no pulo feito do dash).

## Como os sprites de cada objeto são achados

O jogo desenha os sprites de cada objeto em $80D6A7 (X = endereço do objeto,
D = 0). Cada peça vai para a entrada `$E4 & $7F` do OAM sombra ($0700, 4 bytes:
x, y, tile, atributos), e `$E4` anda uma por peça. A rotina sai pelo RTS em
$80D764 ou, com o OAM cheio, por $80D765 (PLX PLX JMP $D5CC). Chamadores: JSR
$D6A7 em $80:D5EF, D606, D61D, D635, D64C, D663, D678, D688, D698 e D6A3.

Ganchos (games/mmx1/src/mmx1_sprites.c; $80D6A7 no recomp.toml):

- $80D6A7 guarda o objeto (X) e a primeira entrada (`$E4 & $7F`);
- $80D764 e $80D765 guardam, para cada entrada desenhada, o dono (todo
  objeto; a categoria diz se é acompanhado: algo que brilha ou ilumina, ou o
  X com aura ou rastro) e o conteúdo dela naquela hora (assinatura de 32
  bits).

As tabelas têm duas gerações (a de agora e a anterior). Com "Sem lentidão" o
jogo roda o quadro lógico seguinte inteiro dentro do vblank, antes de a PPU
desenhar: a tabela de agora já é do quadro seguinte e a assinatura que bate é
a da anterior. Cada entrada usa a geração cuja assinatura bate com o OAM da
PPU (docs/context/mmx1-120fps.md, onde o mesmo problema embaralhava o X).

No começo do desenho da imagem (gancho de render do snes_frame, depois do NMI
que mandou o OAM sombra para a PPU) cada entrada do OAM da PPU que ainda tem a
assinatura guardada é marcada. A conferência evita marcar uma entrada que o
jogo não refez neste quadro. As entradas marcadas vão para a PPU como uma
máscara de 128 bits (`snes_frame_set_glow_sprites`).

A rotina $80D6A7 não está no gen (roda sempre no interpretador), então os
ganchos valem também com `--recomp on --fibers on`.

## Na PPU (fork do LakeSnes)

Terceira mudança do ppu.c (ver o cabeçalho do arquivo): com o brilho ligado,
a PPU grava, para cada pixel da imagem, a entrada do OAM + 1 se o que aparece
na tela principal é um sprite marcado, ou 0 (`ppu_glow_set_enabled`,
`ppu_glow_set_sprites`, `ppu_glow_map`, em ppu_wide.h). Com a entrada, o
mmx1_glow sabe de que objeto é cada pixel (o X, um tiro). Até 17/12/2026 o
mapa só dizia "marcado" (255). Vale também na imagem larga do widescreen. Os
buffers ficam fora da struct `Ppu`, então o save state não muda.

No backends/snes/snes_frame.c:

- os ganchos de render passaram a ter vagas (`SNES_FRAME_HOOK_GLOW` roda antes
  de `SNES_FRAME_HOOK_WIDE`);
- `snes_frame_glow()` devolve a máscara do último quadro e
  `snes_frame_interp_glow()` a do quadro do meio do 120 fps;
- a tarja do widescreen (`snes_frame_mask_wide`) também apaga a máscara.

Quarta mudança do ppu.c (17/12/2026): com `ppu_layers_set_enabled`, cada
pixel da tela principal guarda de onde veio (`ppu_layer_map`: 0 fundo, 1 a 4
os planos BG1 a BG4, com 0x40 somado nos tiles com o bit de prioridade, 0x80 |
entrada do OAM nos sprites) e o índice da CGRAM
que usou (`ppu_color_map`, antes da matemática de cor). Mesmo formato do mapa
do brilho; buffers fora da struct. No snes_frame: `snes_frame_set_layers`,
`snes_frame_layers`, `snes_frame_colors` e as versões `interp_` do quadro do
meio; a tarja do widescreen vira `SNES_LAYER_NONE` (5) com cor 0. Ligado
quando a luz no cenário ou o cenário que brilha estão ligados.

## No vídeo (core/video/video.c)

Depois de desenhar o jogo, com a máscara da mesma imagem:

1. extrai os pixels marcados com a cor deles (textura do tamanho da imagem);
   onde a textura opcional de cores (`video_upload_glow_color`) tem alfa, vale
   a cor de lá (fantasmas e aura);
2. desfoque gaussiano separável: σ 3 na resolução da imagem e σ 4,5 na metade;
3. soma na tela com mistura "screen" (`GL_ONE, GL_ONE_MINUS_SRC_COLOR`),
   ganho pela força da opção e atenuado (0,35) em cima do próprio sprite, para
   não estourar o desenho;
4. desenha o rastro: manchas gaussianas na tela, uma a cada 0,75 px pela linha
   das posições anteriores do tiro, mais finas e fracas para trás.

Segue a curvatura do filtro CRT. Se os shaders do brilho não compilarem, o
vídeo escreve "video: brilho indisponível" e o jogo segue sem brilho. No
Android os shaders vão com `#version 300 es`.

## Cor, posição e rastro (mmx1_glow_after_frame)

Um passe pelo mapa da imagem acumula, para cada objeto acompanhado (as quatro
partes do X contam como um), os pixels dele:

- cor: média dos pixels marcados, pesando os claros e saturados (o miolo
  branco do tiro não decide a cor), com a saturação aumentada 1,6x e o maior
  canal em 1;
- posição: o centro dos pixels marcados;
- força: entre 0,4 e 1, pelo número de pixels (tiro maior, luz maior);
- rastro: as 6 posições anteriores do mesmo objeto, se ele andou até 48 px
  entre dois quadros (mais que isso é outro tiro na mesma vaga).

## Fantasmas (tiros sem sprite num quadro)

O Storm Tornado aparece só num quadro sim, outro não (rotina do objeto em
$83:95C9: `LDA $0B9C / LSR / BCS`, antes do `JSL $82808F` que o inscreve na
lista de desenho). Sem nada a fazer, o brilho dele piscava junto e o rastro
não se formava (ele exige o mesmo tiro no quadro anterior).

Regra geral, em `add_ghosts`: um tiro da fila $1228 que brilhou no quadro
anterior (desenhado de fato, não fantasma), está vivo (+0), tem o mesmo tipo
(+$0A) e ficou sem sprite agora vira fantasma por um quadro:

- os pixels marcados da caixa dele no quadro anterior vão para a máscara
  deste quadro, andados o quanto ele andou na tela (posição +5 e +8 menos a
  câmera $1E4D e $1E50, a mesma conta de $80D6A7), fora da tarja do
  widescreen;
- a cor desses pixels vem da cópia da imagem anterior (`Frame.img`), numa
  textura à parte (`video_upload_glow_color`): na extração, onde ela tem
  alfa, vale a cor de lá no lugar da do jogo;
- a luz herda cor, força e rastro, com a cabeça andada.

Não encadeia (fantasma de fantasma) e não vale se andou mais que 48 px. No
quadro do meio do 120 fps, que tem os sprites do último quadro, o fantasma vai
na metade do caminho. A imagem do jogo não muda: o tornado continua piscando,
só a luz fica contínua, como um brilho no lugar dele nos quadros vazios.

## Aura da carga

Enquanto o objeto da carga ($0C98) está vivo e as faíscas foram vistas há até
8 quadros, os pixels do X entram na máscara com a cor das faíscas (a mesma
conta da cor da luz), pulsando entre 0,25 e 0,85 (seno, um ciclo em uns 14
quadros). A composição atenua o halo em cima do próprio X (0,35), então o que
se vê é um contorno de luz em volta dele, azul no primeiro nível da carga e na
cor do segundo nível depois. A aura também vai no quadro anterior e no do meio
do 120 fps.

## Rastro do dash

Não é brilho: é desenhado na imagem antes de ir para o vídeo
(`mmx_glow_image`, chamado no snes_app.c antes de `video_upload_game`), então
passa pelos filtros como o resto do jogo. A imagem do snes_frame (`--shot`)
não muda.

- Em cada quadro com o X no dash (+2 = $14, ou velocidade de dash), guarda os
  pixels das quatro partes do X (até 64 x 64) com o canto no mapa (posição na
  imagem mais a câmera $1E4D e $1E50), num anel de 16.
- Desenha os de 6, 12 e 18 quadros atrás, parados no mapa, com a cor puxada
  para o ciano (metade a metade) e opacidade 0,53, 0,36 e 0,19. Não desenha em
  cima do X de agora nem na tarja do widescreen.
- Quando o dash acaba, os que já existem somem sozinhos em 18 quadros.

Na Ride Armor (relato do Odin, 18/12/2026: o rastro ficava só na cabeça do
X): com o X montado (+2 do $0BA8 = $2C) o objeto da armadura é o da fila
$0C98-$0E18 com a mesma posição (+5, +8) que o X; ele entra como parte do
jogador (`category`) e o rastro pega a armadura inteira com o X. O dash vem
da armadura (+2 = $0E, ou |+$1A| >= velocidade de dash; $178 andando, $400
no dash); a velocidade do X (+$1C) fica velha enquanto ele está montado e
não conta. Até 96 cópias de pixels por quadro (eram 64). Estado de teste:
scratch/states/penguin_ride_4995.sav (dash com B a partir do 5010).

Com 120 fps a tela mostra o quadro anterior e depois o do meio:
`mmx1_glow_present` recebe qual imagem foi enviada (CURRENT, PREVIOUS ou
MIDDLE). No quadro do meio a cabeça do rastro fica entre a posição de agora e
a anterior.

## Luz no cenário

Os tiros do X, as faíscas da carga e o que brilha com "Brilho dos inimigos"
(tiros, explosões, estouros) viram luzes pontuais que clareiam o cenário em
volta, antes dos filtros (a luz passa pelo CRT como o resto da imagem).

- Luzes: as mesmas da cor e posição do brilho (`Light` em mmx_glow.c), raio
  22 + 40 x força em pixels do jogo, potência 0,85 x força; as 16 mais fortes.
  Os objetos que só iluminam (sem "Brilho dos tiros" ou "Brilho dos
  inimigos") entram na lista sem halo nem rastro (`emits`).
- Quanto cada pixel recebe vem da camada dele (`present_light`): BG1 1,0, BG2
  0,40, BG3 0,55, BG4 0,30, fundo 0,30, sprites do mundo (inimigos, o X) 0,85,
  quem emite 0,25 e a HUD 0 (sprite sem dono no mapa de entradas).
- Shader `k_fs_light` (video.c): para cada luz, f = max(1 - d²/r², 0) e soma
  cor x f² x potência; o total vezes o peso da camada; soma na cor do pixel
  (c x 0,9 + 0,07) x luz, atenuada nos claros (x (1 - c x 0,6)) para não
  estourar nem lavar a imagem. O 0,07 dá um pouco de luz até no preto.
- No quadro do meio do 120 fps a luz fica no meio do caminho entre as duas
  posições e o mapa de camadas é o do quadro do meio.
- `video_upload_light(camadas, w, h, pitch, pesos, luzes, n, emissão, força)`;
  sem luzes nem emissão o passe não roda. Se o shader não compilar: "video:
  luz no cenário indisponível".

A imagem do jogo (`--shot`) não muda; o brilho continua lendo a imagem sem
luz.

## Cenário que brilha

Partes do cenário que têm luz própria (lava, fios, lâmpadas) ganham halo e,
com a luz no cenário ligada, também iluminam em volta. Catálogo em
games/mmx1/src/mmx1_scenery.c: fase ($1F7A), plano (BG1 a BG4) e faixa de
índices da CGRAM, com a força do halo e da luz em volta (0 a 255). Vale só
jogando ($D1 = 2 com $D2 = 4). Desde 24/12/2026 quem aplica o catálogo é
`mmx_glow_scenery_tables` (games/common/mmx_glow.c), e o X3 tem o dele
(games/mmx3/src/mmx3_scenery.c), assim como o X2
(games/mmx2/src/mmx2_scenery.c; tabela em docs/context/mmx2-motor.md).

Como cada entrada foi levantada:

1. capturas do trecho com o mapa das camadas: `MMX_PPU_INFO=quadro
   MMX_PPU_DUMP=arquivo` com `mmx1.visual.glow_scenery=on` grava também
   `arquivo.maps` (largura, altura, camadas e índice da CGRAM de cada pixel);
2. contagem dos índices por camada (cor da paleta e quantos pixels) e
   destaque dos candidatos na captura, em cor viva, para ver que só a parte
   que deve brilhar usa aquele índice;
3. o mesmo índice nas outras capturas da fase, para ver se aparece em outro
   lugar.

| Fase | Plano | CGRAM | O que é | Halo / luz |
|---|---|---|---|---|
| 4 Flame Mammoth | BG1 | $57-$5A | lava das valas (paleta 5; a cor anda) | 150 / 255 |
| 4 Flame Mammoth | BG1 | $5B-$5E | faixas de luz azuis das plataformas e trilhos | 255 / 60 |
| 3 Armored Armadillo | BG1 | $51 | luz no fim do túnel da sala do chefe | 110 / 170 |
| 6 Spark Mandrill | BG1 | $21-$22 | miolo branco dos fios (as faíscas são objetos) | 130 / 50 |

Olhado e deixado de fora: Storm Eagle (o amarelo e o laranja do prédio são
cores da fachada inteira, não lâmpadas), Sigma 1 ($1F7A = 9: o laranja dos
blocos verdes, $68-$69 do BG1, são canos e tanques, não luzes), Launch Octopus, Sting Chameleon,
Boomer Kuwanger e Chill Penguin no começo das fases (nada com luz própria).
Cobertura: o começo de cada fase (trajetos stage1 a stage8 até o quadro
7400) e os estados de checkpoint de scratch/states; o resto das fases e as
outras fases da Sigma ($1F7A 10 em diante) não foram olhados. Uma paleta
trocada no meio da fase pode acender outra coisa com o mesmo índice.

No vídeo: o halo usa a máscara do brilho (os pixels do catálogo entram com a
força da entrada) e a luz em volta é uma textura de emissão (a cor do jogo
vezes a força), desfocada na metade e num quarto da resolução e somada na
passagem da luz (`u_emit`).

Na tela de pausa ($1F24 diferente de zero) o catálogo fica desligado: os
ícones das armas usam os mesmos índices da CGRAM e brilhavam (relato do
Odin, 18/12/2026, fase do Flame Mammoth). Com a correção a pausa fica igual
à de tudo desligado (scratch/states/mammoth_pause_4390.sav).

## Profundidade

O fundo distante fica um pouco desfocado, menos saturado e puxado para a cor
média dele, como se estivesse longe (perspectiva atmosférica). O terreno, os
sprites e a HUD não mudam.

- O que é fundo distante: no X1, o BG2 sem o bit de prioridade (código 2 do
  mapa de camadas). Levantado com o mapa de camadas no começo das oito fases
  e nos checkpoints: o BG2 é sempre o fundo de paralaxe (floresta do Sting
  Chameleon, máquinas do Flame Mammoth, parede do Spark Mandrill, montanhas
  do Chill Penguin, horizonte do mar do Launch Octopus, cidade da Sigma 1,
  interior da mina e da torre); BG2 com prioridade não aparece. O chão da
  frente do Launch Octopus é BG3 com prioridade (42% da tela) e fica de fora.
- Só jogando (`playing`: fase em andamento, sem a tela de pausa).
- Cor da névoa: média do BG2 na imagem (`depth_haze` em mmx_glow.c), puxada
  15% por quadro para a nova; com menos de 2% da tela de fundo, fica a
  anterior.
- No vídeo, na mesma passagem da luz (`k_fs_light`, antes dos filtros): o
  canal G da tabela por código é o peso do fundo. Desfoque binomial 3x3 que
  só soma vizinhos do fundo (a borda com o terreno fica nítida), tira 35% da
  saturação e leva 22% para a névoa. `VideoDepth` em `video_upload_light`.
- Funciona sem a luz no cenário; com ela, a luz vem depois (o fundo
  enevoado recebe a luz do tiro).
- O que é desenhado por cima da imagem do jogo (`snes_frame_set_overlay`,
  os emblemas dos itens da fase) reserva o retângulo dele com
  `snes_frame_overlay_claim`: brilho e cor 0 e camada "nada" no mapa. Sem
  isso o emblema do coração, desenhado sobre o BG2 distante, saía desfocado
  junto com ele (relato do Odin, 18/12/2026).

## Sombra do X

Pedido do usuário em 18/12/2026 (a sombra projetada da prévia da luz); refeita
em 21/12/2026 como luz bloqueada, a pedido dele ("não respeita os objetos em
volta; uma explosão faz um mar de sombras abrir atrás dele"). A versão de
18/12 era a silhueta do X deslocada 3 a 11 px de cada uma das três luzes mais
fortes, escurecendo o desenho até 75% em qualquer lugar perto do X: escurecia
abaixo do normal onde a luz nem chegava, pintava o chão embaixo dos pés, e
cada pedaço de explosão fazia a sua sombra, mudando a cada quadro.

Modelo atual (`shadow_sources` em mmx_glow.c, `VideoShadow` e `k_fs_light`
em core/video):

- Luzes: as mesmas da luz no cenário (tiros, tiros de inimigos, explosões;
  `emits`). As que ficam a menos de 40 px umas das outras viram uma fonte de
  sombra só, no centro delas pesado pela força (os pedaços de uma explosão,
  um tiro carregado); valem as quatro fontes mais fortes, e as luzes das
  outras passam por tudo. A carga em volta do X não faz sombra (vem dele).
  Raio da fonte (penumbra): 3 + 5 x força + 0,4 x espalhamento do grupo, até
  14 px.
- Geometria: luz e personagens no mesmo plano, a luz um pouco à frente; o
  cenário que recebe, atrás. Um pixel p do cenário vê a fonte L pelo ponto
  q = p + (L - p) x 0,35 do plano dos personagens (`SHADOW_DEPTH`): a sombra
  sai 1,5 vez maior, centrada na luz, e se espalha mais com a luz perto. Cinco
  amostras pelo disco da fonte dão a penumbra.
- Quem bloqueia: o X (as partes e a Ride Armor, `VIDEO_CAST_MAIN`) e os outros
  objetos do jogo (inimigos, itens, pedaços; `VIDEO_CAST_OTHER`); quem emite
  luz não. O X não bloqueia abaixo dos próprios pés (`floor_y`: o chão em que
  ele pisa). Um objeto com a fonte dentro da caixa dele (3 px de folga) não a
  bloqueia (`VIDEO_CAST_SKIP`): a explosão sobre o subchefe não faz sombra
  dele. Pixels que bloqueiam a menos do raio da fonte também não contam.
- Quem recebe: BG1 (1,0) e BG3 (0,6). O fundo distante (BG2) e a cor de fundo
  não (no céu do Chill Penguin a sombra virava uma mancha cinza); tiles com
  prioridade, sprites e HUD também não.
- Efeito: a visibilidade de cada fonte multiplica as luzes do grupo dela, e a
  luz bloqueada que chegaria ao pixel o escurece (x `SHADOW_DARK` = 2, até
  70%). A sombra só existe onde a luz chegaria e some junto com ela. Só com a
  perda da luz ela quase não se via; o escurecimento é a parte "exposição".
- Sem a luz no cenário, a sombra traz uma luz própria mais fraca (pedido do
  usuário): força x 0,6, pesos 0,55 no BG1, 0,35 no BG3 e nos objetos, nada
  no resto, e o escurecimento dividido pelo mesmo 0,6.
- Com 120 fps o quadro do meio usa o mapa de camadas dele e as entradas do
  último quadro, como a luz.

Conferido no desktop (janela, sem áudio), antes e depois, com e sem a luz no
cenário (scratch/shadow/run_cmp.sh): explosão do subchefe do Spark Mandrill
(scratch/miniboss/odin_reparado2.sav com scratch/bubble/fight.pad, quadros
1795 a 1830): uma sombra do X do lado oposto ao clarão, sem mancha nos pés e
sem sombra do subchefe; as gotas da gosma fazem sombras pequenas da luz do
tiro. Corredor do Sting Chameleon (Y em 6010, 6030 e 6050): a luz do tiro
quase não chega atrás do X, e a sombra fica fraca (antes era uma silhueta
escura). ctest 5/5. Não visto no Odin. Fica para depois: luz e sombra
respeitarem as paredes (precisa do mapa de colisão do jogo).

## Escuro revelado pela luz

Pedido do usuário em 21/12/2026: a parte apagada da fase do Spark Mandrill
deveria respeitar a luz dos tiros e da aura. Estado do Odin em
scratch/dark/odin_dark.sav.

Como o jogo apaga: subtração de cor ($2131 subtrai, subtela vazia, logo a cor
fixa) no BG1 a BG4 e no fundo, não nos sprites (o X e a HUD ficam normais). A
cor fixa vai de 30,30,30 (apagado) a 15,15,15 (a luz que pisca) e volta; a
paleta não muda. `MMX_PPU_INFO` mostra a matemática de cor e as janelas.

O que fazemos (com a luz no cenário ligada, jogando, `reveal_setup` em
mmx_glow.c e `VideoReveal` em core/video): o backend guarda a matemática de
cor do fim do quadro (`snes_frame_color_math`) e expõe a CGRAM
(`snes_frame_cgram`). Quando o jogo subtrai uma cor fixa de pelo menos 8 (de
31; a introdução subtrai 1 a 3 no cenário da estrada e fica como está), sem
metade e sem janela de cor, o shader da luz pega a cor original de cada pixel
das camadas com a conta (o índice da CGRAM, `snes_frame_colors`) e desfaz a
subtração na proporção da luz que chega ali (luz x 2,5, até 1). Sob a luz dos
tiros, das faíscas da carga e das explosões o cenário aparece com as cores
verdadeiras; a sombra do X corta essa luz como as outras. O escurecimento que
o jogo faz em si não muda.

Conferido no desktop (janela, sem áudio; scratch/dark/shoot.pad: tiros em 3
e 20, carga de 200 a 330): o tiro acende o tanque e o pilar em volta; a carga
acende em volta do X; o tiro carregado, a parede e o pilar. As oito fases
(trajetos de teste) e a introdução sem a revelação (`MMX_REVEAL_LOG=1`). Não
visto no Odin.

## Conferido (17/12/2026, desktop)

- Brilho visto em janela no buster, faíscas da carga, buster carregado, Homing
  Torpedo, Chameleon Sting, Rolling Shield, Fire Wave, Electric Spark,
  Boomerang Cutter e Shotgun Ice (estados na primeira fase da Sigma, senha
  8441 2176 4423), e na fase de introdução.
- Alinhado com widescreen (extra 64, com tarja e HUD nas bordas), no quadro do
  meio do 120 fps (sem vsync) e no filtro CRT com curvatura.
- O jogo não muda: do estado 5550 da Sigma ao 6750 com o trajeto das armas,
  brilho desligado contra Normal e contra Forte com widescreen (24 dumps de
  RAM e capturas iguais), e na intro com `--recomp on --fibers on`, desligado
  contra Forte (22 dumps e captura do 120 fps iguais).
- Menu em português e inglês, com o texto de ajuda. ctest 5/5.
- Storm Tornado com fantasmas (17/12/2026, segunda sessão): capturas da
  janela nos quadros 5662 a 5675 da Sigma (estado de scratch/tornado), sem e
  com o 120 fps, e com widescreen (janela 1600x900); o jogo não muda (52 dumps
  de RAM de 5 em 5 quadros e duas capturas iguais, desligado contra Forte,
  `--recomp off`). ctest 5/5.

- Brilho dos inimigos, aura e rastro (17/12/2026, terceira sessão): capturas
  da janela na intro (míssil, anéis, explosão, estouro, caminhão sem brilho),
  na Sigma (carga com o buster, dash no chão plano) e com widescreen 1600x900,
  120 fps e cores TV juntos, ligando e desligando no meio. O brilho dos tiros
  do X saiu idêntico ao da versão anterior (capturas iguais pixel a pixel). O
  jogo não muda, tudo desligado contra tudo ligado (Forte, inimigos, aura,
  rastro, cores Vivo): fase 2 do 3114 ao 5600 (249 dumps), carga na Sigma (25)
  e intro com `--recomp on --fibers on` (450), RAM e capturas iguais. Custo no
  PC: 0,13 ms por quadro a mais no lado da CPU. ctest 5/5.

- Luz no cenário e cenário que brilha (17/12/2026, quarta sessão): capturas
  da janela na fase 2 (caverna clareada pelos tiros), na fase 4 (lava e
  faixas), com widescreen 1600x900, CRT, Forte e o quadro do meio do 120 fps
  (alinhado). O jogo não muda: fase 2 do 3114 ao 5600, luz ligada contra
  desligada (100 dumps, captura e save state iguais); fase 4 do 3114 ao 7000,
  tudo desligado contra luz, cenário, 120 fps, Forte e inimigos (156 dumps,
  captura e save state iguais). Custo da luz: uns 0,1 ms por quadro.
- Profundidade (17/12/2026, quarta sessão): capturas da janela nas fases 1,
  2, 4, 6 e 8 e na Sigma 1, ligada contra desligada; com widescreen
  1600x900, CRT e o quadro do meio do 120 fps (as margens também). O jogo não
  muda: fase 2 do 3114 ao 5600, tudo desligado contra profundidade, luz,
  cenário, 120 fps, sprites sem limite e Forte (100 dumps, captura e save
  state iguais).

Não visto: no Odin (OpenGL ES, tela de 120 Hz) e o custo do desfoque num
aparelho fraco.

## Cores (core/video, `video.color`)

Ajuste na leitura da imagem do jogo dentro dos shaders dos filtros
(`tex_rgb` em k_fs_game_common), então vale em todos os filtros; o brilho usa
as cores sem ajuste. Por modo (gama, saturação, contraste): original (1, 1, 1),
tv (1,15, 1,08, 1): meios-tons mais escuros, como num CRT de gama ~2,5 visto
numa tela de 2,2; vivid (1, 1,3, 1,06).

## Ideias para as próximas opções

- Mais entradas do cenário que brilha (o resto das fases, as fases da Sigma).
- Profundidade com intensidade (hoje só ligada ou desligada) e névoa por fase
  (cor própria em vez da média).
- Levantar os tipos dos chefes e das fases da Sigma para a tabela de objetos.

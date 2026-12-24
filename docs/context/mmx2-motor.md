# X2: motor, Cx4 e ganchos das melhorias

Estado em 24/12/2026. ROM base: Mega Man X2 (USA), games/mmx2/config/rom.toml.
O motor é o do X1 em outros endereços: a maior parte do que está em
docs/context/mmx1-*.md vale aqui, e este arquivo guarda os endereços do X2 e o
que é diferente. Uma diferença atravessa tudo: **o X2 roda nos bancos
$00-$3F** (o X1, nos $80-$BF). Ganchos, `recomp.toml` e o código gerado usam o
PC como ele é, então aqui os endereços têm a forma `$00:xxxx`.

## Escalonador e código na WRAM

| O que é | X1 | X2 |
|---|---|---|
| laço do escalonador (espera o NMI em seguida) | $808099 | $00:80F8 ($00:8100: `LDA $09CE; BEQ`) |
| início e retomada de tarefa | $8080DA | $00:8139 e $00:8148 |
| saída da tarefa | $8080F8 | $00:8157 |
| yield (1 quadro) e sleep (A quadros) | $808100, $80810C | $00:815F, $00:816B |
| yield condicional do slot 6 | $808121 | $00:8184 |
| criar tarefa | $80813B | $00:81A0 (JSL: $00:81AC) |
| tarefa principal | $80852C | $00:81D7 |
| marca do NMI, contador de NMIs, quadros lógicos | $0B9D, $0B9E, $0B9B | $09CE, $09CF, $09CB |
| cadeia de IRQ da tela | $0BA0 | $09D0 |
| descompressor ligado (slot 6) | $F4 | $F5 (registradores em $F6-$FE) |

Os sete slots de 16 bytes a partir de $30 e as pilhas são iguais aos do X1.

Dois blocos são copiados da ROM para a WRAM no boot e rodam de lá, porque o
Cx4 ocupa o barramento da ROM: o NMI com os envios de vídeo ($7E:2000, da
$08:8000, $5DE bytes) e os pedidos ao Cx4 ($7E:2680, da $00:CCF2, $14F bytes).
A tabela `[recomp.wram]` do recomp.toml diz ao gerador de onde ler cada um, e
assim essas rotinas também são recompiladas.

O comparador por quadro (`compare_mask` em mmx2_game.c) usa as mesmas regras
do X1, mais duas: o contador de sono de uma tarefa ($31,x) pode estar um atrás
quando um dos lados ainda percorre os slots, e $0000-$0009 é rascunho enquanto
o descompressor roda.

## Cx4

O chip (Hitachi HG51B) é emulado no nível de instrução em backends/snes/cx4,
portado do ares (ISC, aviso em third_party). O programa dele está na própria
ROM; a tabela matemática interna é calculada por fórmula e conferida no teste
pelo SHA-256 da original, então nenhum dump entra no repositório. Ele roda em
atraso: a cada acesso da CPU a $6000-$7FFF, anda até o instante do console.
Entra no save state.

`cx4_hooks_add(página, pc, função)` põe um gancho no programa do chip, para as
melhorias que precisam mexer no que ele faz.

Usos no jogo: montar o OAM em toda fase (ver "Sprites"), contas de posição e os
objetos em linhas (a cabeça da abertura e a última forma do Sigma, desenhadas
em tiles no BG3).

## Sprites

No X1 a CPU monta o OAM. No X2 ela só enche uma lista na RAM do chip, e o
programa dele desdobra cada objeto em peças.

- `$00:D42A` (X = objeto) escreve a vaga `$6620` da lista em `$6220`, 16 bytes
  por vaga: x (+$05 do objeto), y (+$08), atributos (+$11), base de tiles
  (+$18), viradas, endereço do mapa de peças. A câmera dos sprites é
  $1E5D/$1E60 ($6621/$6623 na RAM do chip).
- O programa que monta o OAM é a página 0 ($02:8000 da ROM). Em $20 começa uma
  vaga (R15 = endereço dela, R2 = próxima entrada do OAM, em bytes), em $72 R6
  tem o x inteiro da peça, $BD é "próxima peça", $DA é o fim da lista e $EC, o
  OAM cheio. O resultado fica em $6000-$61FF.
- O dono de cada entrada do OAM (120 fps, brilho) sai juntando os dois ganchos:
  games/common/mmx_cx4_sprites.c e games/common/mmx_sprites.
- O chip recorta as peças em y, mas não em x: grava só 9 bits. No 4:3 não faz
  diferença; no widescreen uma peça distante daria a volta e apareceria do
  outro lado, então o gancho em $72 faz o recorte em x.
- As barras da HUD ficam nas mesmas entradas do X1 (docs/context/mmx1-hud.md).

## Variáveis

| Endereço | O que é |
|---|---|
| $D0, $D1, $D2, $D3 | modo, submodo, estado da fase e passo. Jogando: $D0 = 2 e $D1 = 4. Demonstração: $D0 = 0 com o X vivo |
| $1F37 | tela de pausa (não zero) |
| $09D8 | objeto do X: +$02 estado (4 andando, 6 subindo, 8 caindo, $14 dash), +$05 x, +$08 y, +$1A velocidade x ($178 andando, $375 no dash) |
| $09FF | vida do X (`& $7F`) |
| $0CC8 | Ride Armor |
| $1E5D / $1E60 | câmera (x, y); a desenhada fica em $B5/$B7 |
| $1E66 / $1E68 | limites x da câmera na sala |
| $1E99, $1E9D / $1EA0 | modo e câmera do BG2 (modos iguais aos do X1: 12 fixo, 6 redesenho) |
| $1F1F | objeto do chefe com a barra na tela (0 = nenhum); a vida dele em +$27 |
| $1FAD | fase (tabela abaixo) |
| $1FAE | fase dos X-Hunters em que está (0 a 4) |
| $1FB3, $1FB4 | vidas; ponto de retorno |
| $1FB6-$1FB9 | sub-tanques ($80 = tem) |
| $1FBB + 2k | arma k (0 a 7): bit 6 = tem (chefe vencido) |
| $1FCB, $1FCD, $1FCF | Giga Crush (peça do corpo), radar (capacete), buster: $40 = tem |
| $1FD0 | bits 0-3 armadura, 4-7 sub-tanques |
| $1FD1, $1FD3 | vida máxima (16 + 2 por coração); corações |
| $1FD2 | $40 = introdução concluída |
| $1FD6-$1FD8 | os três X-Hunters: posição no mapa (1 a 8), bit 6 = a fase já foi vencida, bit 7 = ainda não apareceu ou já perdeu |

Fases ($1FAD): 0 introdução, 1 Morph Moth, 2 Wire Sponge, 3 Bubble Crab, 4
Flame Stag, 5 Magna Centipede, 6 Crystal Snail, 7 Overdrive Ostrich, 8 Wheel
Gator, 9 a 12 X-Hunters (a 12 é a revanche com os oito chefes).

A última fase ($1FAE = 4) carrega de novo a da Magna Centipede ($00:BFB8); lá
o inimigo id 8 ($29:8000, em x 3704) vira o id 104 e traz a cena do Zero e do
Sigma (sala em x 3584). Depois o X desce um poço até o segundo Sigma (id 103,
sala em y 3328) e a forma em linhas (id 94, Cx4 no BG3).

## Objetos

Filas, com o tipo em +$0A:

| Faixa | O que é |
|---|---|
| $0B48 | faíscas da carga do buster |
| $0D18, 15 x $40 | inimigos |
| $10D8, 9 x $40 | tiros do X |
| $1318, 8 x $40 | tiros dos inimigos |
| $1518, 16 x $30 | itens e outros |
| $1818, 40 x $20 | efeitos |
| $1D18, 16 x $10 | eventos invisíveis (gatilhos) |

Tipos levantados nas oito fases e nas dos X-Hunters, para o brilho
(games/mmx2/src/mmx2_glow.c):

- Tiros dos inimigos que são objetos físicos e **não** brilham: 03 capacete, 06
  sucata, 08 semente da Wire Sponge, 09 filhote na bolha (Bubble Crab), 0A
  pedaço de inimigo, 0B cristal, 10 fio, 14 estrela e 16 peça que prende o X
  (Magna Centipede), 1D osso, 1E mina, 1F roda, 20 míssil. Os outros brilham.
- Itens que brilham: 01 energia de arma, 02 vida, 05 sub-tanque, 0B coração. O
  07 é a porta do chefe e o 17, a porta dos X-Hunters (o Bubble Crab não tem).
- Efeitos que brilham: 01 faísca, 02 explosão, 0B estouro, 26 fogo no chão, 3A
  orbe de luz.

Os aprimoramentos visuais são os do X1 (docs/context/mmx1-brilho.md), menos
"Cenário que brilha": ele depende de um catálogo por fase, que não foi feito.

## Senha

16 dígitos de 1 a 8. O decodificador fica em $00:F163-$F2EE. Com o
`password_pad.py` do X2 dá para digitar qualquer uma num trajeto de teste.

| Senha | Leva a |
|---|---|
| 1528 3834 3451 2281 | seleção de fases, nenhum chefe vencido |
| 7561 3854 3524 8281 | os oito vencidos: fases dos X-Hunters |
| 8267 8153 6728 7651 | os oito vencidos, com todos os itens |

Tempos do boot: START no 900 leva ao título; START no 1200 começa o jogo; DOWN
no 1150 e START no 1200 abrem a senha (grade pronta no 1450); a seleção de
fases está pronta no 2450.

## Salvamento, som e dificuldade

São os módulos do X1, agora em games/common, com uma tabela de endereços do X2
em mmx2_game.c.

- **Salvamento** (mmx_save): guarda o que a senha guarda, inclusive os
  X-Hunters. Ganchos em $00:82ED e $00:835C (abertura), $00:9216 e $00:922C
  (tela da senha) e no sleep, $00:816B.
- **MSU-1** (mmx_msu): a rotina de música é a $00:8465 (música nova em
  $00:847A, recomeço em $00:8486), a fila de som fica em $09A2/$09D3. As
  músicas são os blocos $11 a $31; **a faixa é a música menos $11** (no X1,
  menos $10), conferido pelo som contra um pacote real (cromagrama das músicas
  vistas nos trajetos). A $11, da abertura, fica no SPC.
- **Dificuldade** (mmx_diff): dano no X em $08:D9E0 e $08:DC0B; dano nos
  inimigos em $08:DB02 (tabela $F3A4). O X2 não tem luta de roteiro na lista
  de exceções: a do X1 é o Vile da introdução.

## Lentidão

Quadros perdidos ($09CF menos $09CB) nos trajetos das fases, do 2450 ao 5000,
com vida infinita, contando só o jogo (telas de carregamento e recomeços de
fora). Cada fase tem de 1.000 a 1.500 quadros de jogo. Medido em 24/12/2026,
já com o trecho acelerado:

| Fase | original | widescreen | widescreen + "Sem lentidão" |
|---|---|---|---|
| Bubble Crab | 5 | 112 | 0 |
| Morph Moth | 14 | 108 | 0 |
| Crystal Snail | 17 | 28 | 0 |
| Magna Centipede | 0 | 20 | 0 |
| X-Hunters 1 | 1 | 14 | 0 |
| Wire Sponge | 0 | 12 | 0 |
| Wheel Gator | 0 | 1 | 0 |
| Flame Stag, Overdrive Ostrich | 0 | 0 | 0 |

**Trecho acelerado** (24/12/2026, `snes_overclock_section`, vale para os três
jogos): carregar as linhas e colunas de tiles das margens é trabalho que o
console não teria, e tirava tempo da lógica do jogo. Enquanto ele roda, a CPU
emulada fica mais rápida; no resto do quadro, não. Antes disso o X-Hunters 1
perdia 131 quadros e o Flame Stag, 33. O que sobra vem dos objetos a mais
vivos na tela larga.

Desde 24/12/2026 os três jogos rodam sempre sem lentidão
(docs/context/mmx1-lentidao.md); as duas primeiras colunas valem com
`mmx2.slowdown = on`. O laço de espera é o $00:8100-$00:8105. O `--compare` não liga o overclock: para
medir, use `MMX_RAM_DUMP` e os dois contadores.

Custo da emulação no PC de desenvolvimento, sem o código recompilado, por
quadro (X1 no trajeto da fase 4 entre parênteses): original 7,6 ms (6,5);
widescreen 10,5 ms (8,6); widescreen com "Sem lentidão" 11,3 ms (9,2). Com
`--recomp on --fibers on` sobe para 15 ms: hoje o código recompilado custa mais
que o interpretador, nos dois jogos.

## Widescreen

O mecanismo é o do X1 (docs/context/mmx1-widescreen.md) e o código é comum:
games/common/mmx_wide (cenário, surgimento, "na tela?", HUD) e
games/common/mmx_margin (tarjas, espelhos, portas, inimigos que esperam). O X2
entra com as tabelas de games/mmx2/src/mmx2_wide.c, que têm os endereços de
todos os ganchos; o motivo de cada exclusão está no recomp.toml.

O que é só do X2:

- **Recorte das peças em x**, no programa do Cx4 (ver "Sprites").
- **Animação de tiles por faixa de câmera** ($01:AD21, inimigo id 2): ele anima
  a superfície da lava do Flame Stag e se apaga com a câmera fora da faixa.
  Nascendo S px antes, apagava-se e não voltava. A faixa cresceu junto com a
  tela.
- **Inimigos que esperam a faixa do 4:3** (`k_held_enemy_ids`): os subchefes da
  Magna Centipede (51) e da Crystal Snail (83), que travam a câmera ao nascer
  sem olhar onde o X está, e os oito chefes (29, 30, 35, 52, 53, 56, 59, 60,
  69). Na revanche as salas são coladas: o chefe da sala vizinha nascia junto e
  carregava os gráficos dele por cima dos do chefe da vez.
- **Eventos que esperam** (`k_gated_event_ids`): 12, 14 e 15.
- **Salas de chefe que não são a da fase** (`mirror_boss_rooms`): as dos
  X-Hunters (`k_hunter_room_x`), as da revanche e as do Sigma. São de uma tela,
  e as margens espelham a própria sala dos dois lados, do começo ao fim. Nas
  dos X-Hunters o espelho pula a folha da porta.
- **Blocos do mapa trocados pelo jogo** ($2A:A939; no X1, $84:8137): só iam
  para a tela perto do 4:3. O portão direito da sala do Sigma faltava na
  margem.
- **BG3**: água e céu (Bubble Crab, Flame Stag, X-Hunters 2) dão a volta e
  continuam na margem; texto e objetos em linhas, não. O PPU decide por linha
  (`ppu_wideFindSparse`): se a linha do mapa tem tile vazio, a cópia não
  aparece.
- **Janela fechada**: a última luta fecha a janela da PPU em 1 pixel na beira
  (0-0). A margem copia o que vale na beira, e ficava preta. Uma janela de 1
  pixel na beira agora não apaga nada na tela larga (`ppu_inWindow`).
- **Facho de luz** (24/12/2026): as beiras calculadas pelo Cx4 são guardadas sem
  corte, e a margem continua o facho (games/common/mmx_cx4_beam.c, feito para o
  X3; docs/context/mmx3-motor.md).
- **Saída da fase** (24/12/2026): a sala do chefe escurece com a imagem larga e só
  depois a tela da arma nova passa para 256 px.
- **Tremor de tela**: as beiras de espelho aceitam a câmera até 16 px fora do
  limite (`WIDE_EDGE_SHAKE`), senão o espelho piscava nas quedas do Violen.

Conferido no desktop, com margem 71 (e 32, 64 e 96 em amostra): introdução,
as oito fases em todos os pontos de retorno, corredores e salas de chefe,
X-Hunters 1 a 4, revanche, salas dos X-Hunters nas fases da Ostrich, Stag,
Sponge e Snail, sala do Zero e do Sigma, segundo Sigma, forma em linhas, saída
de fase, arma nova, senha, pausa e seleção. Falta ver as salas dos X-Hunters
nas fases da Moth, da Centipede e do Gator.

## Itens da fase

Emblemas do que falta pegar, como no X1 (docs/context/mmx1-widescreen.md): opção
`mmx2.widescreen.items`, tabela em games/mmx2/src/mmx2_items.c. O coração (item
$0B) e o sub-tanque (item $05) levam no parâmetro o próprio bit de $1FD3 e
$1FD0; a peça da cápsula (objeto da fila 3, id 77) sai da fase ($29:932A, com
$06:D721 e $06:D7DF).

| Fase | Coração ($1FD3) | Sub-tanque ($1FD0) | Armadura ($1FD0) |
|---|---|---|---|
| 1 Morph Moth | $01 | – | corpo $04 |
| 2 Wire Sponge | $80 | $40 | – |
| 3 Bubble Crab | $40 | $80 | – |
| 4 Flame Stag | $02 | $20 | – |
| 5 Magna Centipede | $08 | $10 | – |
| 6 Crystal Snail | $10 | – | capacete $01 |
| 7 Overdrive Ostrich | $04 | – | pernas $08 |
| 8 Wheel Gator | $20 | – | braços $02 |

Na seleção de fases o chefe sob o cursor sai de $1E81 (linhas de 9 bytes). O
Shoryuken (terceira fase dos X-Hunters) é segredo e não aparece. Os emblemas
somem com a barra do chefe ($1F1F) e na saída da fase ($D2 = $0A). Conferido por
imagem: seleção (os oito chefes), as oito fases, o coração do Morph Moth pego de
verdade, a luta com seis chefes e a volta à seleção depois de vencer dois.

## Cenário que brilha

games/mmx2/src/mmx2_scenery.c, levantado como no X1 (docs/context/mmx1-brilho.md)
em todos os pontos de retorno e nos trechos entre eles:

| Fase | Plano | CGRAM | O que é | Halo / luz |
|---|---|---|---|---|
| 1 Morph Moth | BG1 | $47 | tubo aceso do casulo | 60 / 60 |
| 2 Wire Sponge | BG2 | $71 | luzinhas da sala do chefe | 255 / 60 |
| 3 Bubble Crab | BG1 | $47, $4A, $4D-$4E, $5C | lâmpadas do prédio submerso | 200-255 / 40-90 |
| 3 Bubble Crab | BG2 | $62-$63, $6E | plantas e luzes do fundo | 90, 200 / 0 |
| 4 Flame Stag | BG2 | $68-$69, $6D | lava que sobe e o reflexo nos canos | 150 / 255 |
| 5 Magna Centipede | BG1 | $19-$1B, $1C-$1D | luz azul dos trilhos, lâmpadas do piso | 170, 230 / 40, 50 |
| 6 Crystal Snail | BG1 | $3D-$3E, $45-$46 | cristais azuis, tubos de luz | 150, 130 / 90 |
| 6 Crystal Snail | BG2 | $7C | luzinhas do túnel | 230 / 0 |
| 7 Overdrive Ostrich | BG1 | $38-$39 | lâmpadas do teto da base | 200 / 130 |
| 8 Wheel Gator | BG1 | $41-$42 | lâmpadas do teto | 200 / 110 |
| 8 Wheel Gator | BG1 | $31, $38-$39 | olho do dinossauro | 130, 90 / 120, 90 |
| 10 X-Hunters 2 | BG2 | $54-$57 | luzes das torres | 210 / 60 |
| 12 X-Hunters 4 | BG1 | $39-$3A | base das cápsulas da revanche | 170 / 90 |
| Sigma em linhas | BG3 | $01-$03 | a cabeça em aramado verde | 220 / 110 |

A última entrada só vale com o inimigo 94 na tela: os diálogos do BG3 usam as
mesmas posições da paleta. Olhado e deixado de fora: a grade cor-de-rosa atrás
das torres do Wire Sponge (BG2 $79; na sala do chefe a mesma cor pinta canos), as
lâmpadas do segundo trecho do Overdrive Ostrich (BG1 $48-$49, a cor das vigas),
a introdução e as fases 1 e 3 dos X-Hunters (nada com cor só de luz).

## Recompilação

Perfis dos trajetos de games/mmx2/scripts/pads, 513 rotinas na lista e 453
geradas (113 cedem a vez). Com todas ligadas (`--recomp on --fibers on
--compare 4`), os 12 trajetos dão 0 divergências: introdução, menus e
demonstração até o quadro 4600, e as nove fases do 2450 ao 4600.

## Falta

- Trajetos que joguem as fases até o fim: os de hoje cobrem o começo. As cenas
  adiante foram vistas por ponto de retorno e escrita na RAM, não jogando.
- Jogar no Odin.

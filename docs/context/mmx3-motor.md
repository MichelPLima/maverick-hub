# X3: motor, Cx4 e ganchos das melhorias

Estado em 24/12/2026. ROM base: Mega Man X3 (USA), games/mmx3/config/rom.toml.
O motor é o do X2 com pouca coisa mudada: o que está em
docs/context/mmx2-motor.md (escalonador, código na WRAM, Cx4, sprites, filas de
objetos) vale aqui, nos bancos $00-$3F também. Este arquivo guarda os endereços
do X3 e o que é diferente.

## Escalonador

| O que é | X2 | X3 |
|---|---|---|
| laço de espera do NMI | $00:8100 | $00:8103 (`LDA $09CE; BEQ`, até $00:8108) |
| início de tarefa | $00:8139 | $00:813C |
| saída da tarefa | $00:8157 | $00:815A |
| yield, sleep (A quadros), yield do slot 6 | $00:815F, $816B, $8184 | $00:8162, $816E, $8187 |

As variáveis do escalonador são as mesmas ($09CE, $09CF, $09CB, $09D0, slots a
partir de $30). O código copiado para a WRAM também: o NMI em $7E:2000 (da
$08:8000, $624 bytes) e os pedidos ao Cx4 em $7E:26A0 (da $00:D770, $14F
bytes).

## Cx4 e sprites

O programa do chip é o do X2: as páginas 0 a 7 são iguais byte a byte. A 0 monta
o OAM, com os mesmos pontos ($20, $72, $BD, $DA, $EC). O objeto entra na lista em $03:8F70 (no
X2, $00:D42A). Os dois jogos usam games/common/mmx_cx4_sprites.c.

A página 4 ("trapézio", comando $22) calcula as beiras dos fachos de luz: ver
"Widescreen".

## Variáveis

Até $1F37 os endereços são os do X2 (modo, câmera, limites, X em $09D8, vida em
$09FF, barra do chefe em $1F1F). A partir daí tudo anda um byte:

| Endereço | O que é |
|---|---|
| $1E81 | cursor da seleção de fases: linha de 9 bytes de $06:9C04, com a fase em +8 |
| $1FAE | fase (tabela abaixo) |
| $1FAF | fase do laboratório do Doppler em que está (0 a 3; 5 depois do fim) |
| $1FB0 | cenas entre fases já vistas ($40 com dois chefes vencidos, $E0 com os oito) |
| $1FB2 | $40 = o Zero saiu do jogo, $80 = o X tem o sabre dele |
| $1FB4, $1FB5 | vidas; ponto de retorno |
| $1FB7-$1FBA | sub-tanques ($80 = tem) |
| $1FBC + 2k | arma k (0 a 7): bit 6 = tem (chefe vencido) |
| $1FCC | $40 com o chip dos braços |
| $1FD0 | buster: $40 no jogo novo, 0 pela senha; nada na ROM lê esse byte |
| $1FD1 | bits 0-3 armadura (capacete, braços, corpo, pernas), 4-7 sub-tanques |
| $1FD2, $1FD4 | vida máxima (16 + 2 por coração); corações, bit = fase - 1 |
| $1FD3 | $40 = introdução concluída |
| $1FD7 | bits 0-3 Ride Armors (Chimera, Kangaroo, Hawk, Frog), 4-7 chips (capacete, braços, corpo, pernas: $10, $20, $40, $80) |
| $1FD8 | Bit, Byte e Vile, bits 0-5 (o 4 = Vile vencido) |

Fases ($1FAE): 0 introdução, 1 Blast Hornet, 2 Blizzard Buffalo, 3 Gravity
Beetle, 4 Toxic Seahorse, 5 Volt Catfish, 6 Crush Crawfish, 7 Tunnel Rhino, 8
Neon Tiger, 9 fase do Vile (o teletransporte, item 26, fica nas fases 2, 5 e
6), 10 a 13 laboratório do Doppler ($1FAF + 10; 12 é a revanche, 13 o Sigma) e
14, que entra no lugar da 11 se o Vile ainda não foi vencido ($1FD8 bit 4;
$00:C4D4): sem ele o chefe é o Volt Kurageil.

O mapa começa em x 256: a primeira tela de cada fase é vazia. A câmera do BG2
nesse ponto muda de fase para fase (`k_bg2_start_x` em mmx3_wide.c).

## Objetos

As filas são as do X2, com o tipo em +$0A e o subtipo em +$0B. Tabelas de
rotinas no banco 0: itens $F49B, efeitos $F527, eventos $F6CF, inimigos $FA2F.
Dados dos objetos no banco $3C; a lista da fase é montada em $7E:F800.

O Zero usa a vaga do X ($09D8), os tiros e a carga dele. Chama-se na pausa, com
R e depois START.

Tipos levantados nas quinze fases e nas lutas (games/mmx3/src/mmx3_glow.c):

- **Tiros dos inimigos que brilham**: 05 orbe das paredes, 06 bola roxa, 09 e 0A
  choque, 12 laser, 1D orbe e lâmina do Godkarmachine O'Inary, 22 Gravity Well,
  23 Acid Burst, 25 Ray Splasher, 27 Triad Thunder, 2A anéis e bolas de fogo do
  Bit; 1A só no subtipo 2 (orbes do Volt Kurageil) e 2C só nos 2 e 4 (fogo do
  Sigma). Os outros são mísseis, brocas, minas, socos e escudos.
- **Itens que brilham**: 01 energia de arma, 02 vida, 05 sub-tanque, 0B
  coração. O 07 é a porta do chefe, o 17 a porta das salas do Bit e do Byte e o
  26 o teletransporte.
- **Efeitos que brilham**: 02 explosão, 0B estouro no X, 0E energia que se solta
  do chefe derrotado, 1C carga do Blizzard Buffalo, 2D holofotes, 34 tiro
  carregado que se desfaz; 09 só no subtipo 1 (clarão na boca da arma; o 0 é
  fumaça da Ride Armor).
- A plataforma das Ride Armors é o inimigo 47; a posição real dela está em
  $06:B0BC (4 bytes por fase).

**Cenário que brilha** (mmx3_scenery.c): lâmpadas do esgoto do Toxic Seahorse e
dos cilindros do Volt Catfish, luzes redondas da primeira fase do laboratório, a
lava da fuga e o Sigma em aramado. Nas outras fases nenhuma cor é só de luz.

## Itens da fase

Os emblemas do que falta pegar (docs/context/mmx1-widescreen.md) saem das
rotinas com que o próprio jogo conta os itens na seleção: $03:85D2 corações,
$03:862F sub-tanques e Ride Armors, $03:868C cápsulas.

| Fase | Além do coração |
|---|---|
| Blast Hornet | Ride Armor Chimera, chip do capacete |
| Blizzard Buffalo | sub-tanque, pernas |
| Gravity Beetle | Ride Armor Frog, chip dos braços |
| Toxic Seahorse | Ride Armor Kangaroo, chip das pernas |
| Volt Catfish | sub-tanque, corpo |
| Crush Crawfish | Ride Armor Hawk, chip do corpo |
| Tunnel Rhino | sub-tanque, capacete |
| Neon Tiger | sub-tanque, braços |

Só se leva um chip (cápsula em $13:C00A): com qualquer um, o emblema dos outros
some. Os desenhos e a montagem são de games/common/mmx_items.c, comum ao X1.

## Senha

16 dígitos de 1 a 8, na grade 4x4. O decodificador fica em $00:F1DE-$F2CA. Na
tela da senha, Y aumenta o dígito e B **sai** (no X2 o B diminui).

| Senha | Leva a |
|---|---|
| 1648 2834 3141 2241 | seleção de fases, nenhum chefe vencido |
| 3661 4864 3324 6221 | os oito vencidos: laboratório do Doppler |

Tempos do boot: START no 900 leva ao título; START no 1100 começa o jogo; DOWN
no 1100 e START no 1150 abrem a senha (grade pronta no 1390); a seleção de
fases está pronta no 2400, ou no 2750 com os oito vencidos (há uma cena antes).

## Salvamento, som e dificuldade

- **Salvamento** (mmx_save): o que a senha guarda, inclusive chips, Ride Armors,
  Bit, Byte e Vile e o Zero. Mais uma coisa que ela não guarda: a fase do
  laboratório ($1FAF). Pela senha o jogador volta sempre à primeira; pelo
  salvamento, à que faltava. Ganchos em $00:8347 e $00:83B6 (abertura), $00:9014
  (tela da senha) e no sleep, $00:816E. Conferido: a RAM carregada é igual à que
  a senha equivalente deixa, menos $1FD0.
- **MSU-1** (mmx_msu): a rotina de música é a $00:84D7 (música nova em
  $00:84EC, recomeço em $00:84F8). A cena vira música pela tabela $06:8077. As
  músicas são os blocos $11 a $31 e **a faixa é a música menos $11**, como no
  X2. Conferido por cromagrama das 31 cenas contra um pacote real: 15 músicas
  têm a faixa certa em primeiro lugar e 3 em segundo, por 0,03 ou menos; as
  outras são vinhetas ou arranjos diferentes, e nenhuma aponta outro
  deslocamento. A faixa 23 não existe no pacote porque a cena $28 toca a música
  $30. Com a faixa em volume 0 o SPC fica mudo; o que se ouve no título é o
  efeito elétrico do logotipo, igual ao original.
- **Dificuldade** (mmx_diff): dano no X em $04:CDFB e $04:D08F; dano nos inimigos
  em $04:CF3D (tabela $E4A5). $13:D845 e $3C:C1C6 partem da vida já alterada e
  não precisam de gancho. Conferidos os cinco níveis nas fases do Blast Hornet
  e do Crush Crawfish.

## Lentidão

Quadros perdidos ($09CF menos $09CB) nos trajetos, do 3300 ao 5000, com vida
infinita, contando só o jogo:

| Fase | original | widescreen | widescreen + "Sem lentidão" |
|---|---|---|---|
| Crush Crawfish | 2 | 7 | 0 |
| Blast Hornet | 0 | 5 | 0 |
| Volt Catfish | 0 | 2 | 0 |
| Neon Tiger | 0 | 1 | 0 |
| Blizzard Buffalo, Gravity Beetle, Toxic Seahorse, Tunnel Rhino, Doppler 1 | 0 | 0 | 0 |

Desde 24/12/2026 os três jogos rodam sempre sem lentidão
(docs/context/mmx1-lentidao.md); as duas primeiras colunas valem com
`mmx3.slowdown = on`. Cada trajeto tem de 500 a 1.300 quadros de jogo. O widescreen perde pouco porque
o trabalho a mais das margens roda com a CPU acelerada (docs/context/mmx2-motor.md,
"Trecho acelerado").

## Widescreen

O mecanismo é o do X1 e do X2 (games/common/mmx_wide e mmx_margin), com as
tabelas de games/mmx3/src/mmx3_wide.c. O motivo de cada exclusão da recompilação
está no recomp.toml. O que é do X3:

- **Facho de luz** (games/common/mmx_cx4_beam.c): o chip corta as beiras do facho
  em 0-255, e a margem copiava a beira. O gancho na página 4 guarda as beiras sem
  corte e a margem desenha o facho com a inclinação certa. Vale também para o X2.
- **Fim do mapa do BG2**: em algumas salas o mapa do BG2 acaba antes do BG1. Com
  `bg2_layout` ($EC00) e `bg2_screens` ($A600), a margem vira espelho a partir
  da última tela com conteúdo.
- **Chefes desenhados no BG2** (`k_bg2_bosses`): Maoh (inimigo 80), Press
  Disposer (90), Godkarmachine O'Inary (93) e Volt Kurageil. O plano é vazio em
  volta deles, e o espelho das salas de chefe repetia garras e pés na margem.
  Agora só o corpo entra nela.
- **Telhado do Maoh** (`open_room`): a luta fecha a câmera no meio do telhado; o
  cenário continua de verdade nos dois lados, sem tarja.
- **Salas entre portas id 17** (`k_door_room_x`): as do Bit e do Byte, no meio
  das fases, a do Vile e a que antecede o chefe na fase 14.
- **Inimigos que esperam a faixa do 4:3** (`k_held_enemy_ids`): chefes e
  subchefes, que param o X e tomam a sala assim que rodam. A lista está
  comentada no arquivo.
- **Eventos que esperam** (`k_gated_event_ids`): 3, 9, 12 a 16, 30 e 33, que mexem
  em cores, camadas ou blocos do mapa ao nascer. Sem isso, recomeçar logo depois
  do alarme da introdução escurecia a fase inteira.
- **Porta que apaga os inimigos** ($04:D394): os que a margem fez nascer antes
  dela ficam.
- **Animação de tiles por faixa de câmera**: a do X2, em $07:8557.
- **Tela da arma nova** (`mmx_margin_weapon_screen`): a saída da fase escurece com
  a imagem larga e só então passa para a tela de 256 px. Vale para o X2 também.

Conferido no desktop com margem 71: as quinze fases, todos os pontos de retorno,
corredores e salas de chefe, os oito fins de fase, Bit, Byte e Vile, chefes do
laboratório, revanche, Sigma, Kaiser Sigma, fuga e final, pausa, senha,
seleção, Ride Armors e o Zero.

### Mudanças na PPU que valem para os três jogos

- **Soma de cor com a tela apagada pela janela**: quando a janela força a tela
  principal a preto, a PPU não divide a soma por dois. Sem isso o feixe da Ride
  Armor saía com metade da luz.
- **Primeiras linhas apagadas**: se o jogo estoura o VBlank e as primeiras linhas
  saem apagadas, as margens tomam as beiras da primeira linha acesa. Antes
  ficavam lisas por um quadro (começo da fuga). O preto no alto desse quadro é
  do original.

## Recompilação

Perfis dos trajetos de games/mmx3/scripts/pads. O gerador converte 530 rotinas;
67 ficam no interpretador. Com todas ligadas (`--recomp on --fibers on --compare
4`), os 12 trajetos dão 0 divergências: as nove fases até o quadro 5000, a
introdução até o 8000, os menus até o 3600 e a demonstração até o 18000.

## Falta

- Trajetos que joguem as fases até o fim. As cenas adiante foram vistas por ponto
  de retorno, save state e escrita na RAM.
- Jogar no Odin.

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
| $80DC65 / $80DC7F | $80DC36 | coluna de surgimento dos inimigos em câmera - 32 (esquerda) ou câmera + 256 (direita) | desloca S para fora |
| $80DCC1 / $80DCC6 | $80DCDB | rolagem vertical: 10 colunas a partir de câmera - 32 | começa S antes e cobre 2S/32 colunas a mais |
| ver abaixo | seis rotinas | "objeto na tela?" | aceita S a mais de cada lado |
| $80D7AB | $80D76A | peça de sprite descartada se x + 16 >= $10F | aceita de -16-E a 255+E; fora disso desvia para SEC/RTS em $808B15 |

As camadas: $1FA1 = endereço do tilemap em carga ($5000 BG1, $5800 BG2),
$1FA3/$1FA5 = câmera dela, preenchidos por $80BA53 (BG1) e $80BA8A (BG2). A
câmera do BG1 é $1E4D/$1E50 (anterior em $1E6A/$1E6C); a do BG2, $1E8D/$1E90.
Os dois tilemaps têm 64x32 tiles (512 px), então a faixa carregada (até
256 + 2 x 96 + 32) cabe sem sobrescrever o que está na tela. Os limites da
câmera de cada sala ficam em $1E56/$1E58 (rotina da câmera em $80DDDB).

## Surgimento de inimigos

$80DC36 cria os inimigos da coluna de 32 px que entra na borda (câmera - 32
ou câmera + 256; na rolagem vertical, 10 colunas a partir de câmera - 32),
pela lista da fase em $7EF800 (entradas de 5 bytes; o primeiro byte marca "já
surgiu" e volta a 0 quando o objeto some, em $828387). Com widescreen essas
colunas vão S pixels para fora, com S = E arredondado para 32 (96 para
E = 71): o inimigo surge fora da tela larga, e não dentro da margem (no 4:3
ele "aparecia do nada" a E pixels da beira).

Só deslocar não basta: as rotinas dos objetos perguntam "estou na tela?" com
a largura original e se apagam (a lista volta a 0, mas a coluna já passou).
Foi o que deixou a fase de introdução sem inimigos e a abelha invisível numa
versão anterior. Todas as checagens desse tipo (`LDA $05; SEC; SBC $1E4D;
CLC; ADC #K; CMP #W; BCS fora`) têm gancho no CMP, que aceita S a mais de cada
lado e põe o carry como o original (algumas devolvem o carry para quem
chamou):

| CMP | Rotina | W |
|---|---|---|
| $80DDC0 | $80DDB4 | $140 |
| $82807A | $82806E | $180 |
| $82809B | $82808F | $1C0 |
| $8280C0 | $8280B4 | $140 |
| $838954 | $838948 | $200 |
| $839646 | $83963A | $140 |

Medido com `MMX_OBJ_TRACE` (posição de cada nascimento e fim em relação à
câmera): no trajeto até a abelha, 25 nascimentos e 24 fins, nenhum dentro da
margem visível. Nas oito fases sobraram três nascimentos na margem, todos de
objetos criados por outros objetos (fase 4, id 42 em -49; fase 6, id 69 em
276), e fins na margem que são legítimos (morto pelo jogador, ou saindo por
baixo da tela).

## Gráficos dos inimigos

Os gráficos dos inimigos de cada trecho são carregados por eventos da lista
da fase: objetos da fila do tipo 2 ($1D08, 16 x $10) com id 21 ($83FD7B,
pela tabela $80:F59A). O evento dispara quando o X passa do x dele
($83FDD3: `LDA $0BA8,x; CMP $00,x` com X = 5; com X = 8 o eixo é o y). Só
depois disso os inimigos do trecho recebem a base de tiles ao nascer (+$18
do objeto; os voadores id 15 do começo da introdução usam $60).

Com os inimigos surgindo S px antes, eles nasciam antes do evento, ficavam
com base 0 e eram desenhados com os tiles de outro gráfico até sumir (relato
do Odin, 16/12/2026). O gancho em $83FDE1 soma S à posição do X quando o
eixo é o x, e o evento dispara S px antes, junto com o surgimento. Conferido
no intro_full.pad: os id 15 recebem $60 um quadro depois de nascer, como no
4:3. Risco que sobra: um inimigo do trecho anterior ainda vivo na margem
esquerda, se usar a mesma área da VRAM, pode ser redesenhado com os
gráficos novos.

A rotina $83FDD3 é chamada de três lugares: a criação do evento ($83FD99),
o estado "X à direita" ($83FDAB, espera X < x e chama o tratador da ida para
a esquerda) e o "X à esquerda" ($83FDC0, espera X >= x, tratador da ida para
a direita). O gancho soma S nos três: um limiar só, em x - S. Indo para a
esquerda o disparo vem 2S depois do surgimento dos inimigos (risco antigo).
Deslocar para o lado do movimento (X - S no estado "à direita") foi tentado em
16/12/2026 e não serve: depois do disparo para a direita em X + S >= x, a
condição X - S < x já vale e o evento dispara de novo, alternando os gráficos
(o id 41 da introdução ficou sem gráficos).

Com a câmera travada (limites a até 64 px um do outro: corredor do chefe,
sala do chefe) o gancho não soma nada: nada surge antes ali. Relato do Odin
(16/12/2026, fase do Armored Armadillo): passando pela porta da sala do chefe
ela ficava "toda bugada". O evento que carrega os gráficos do chefe disparava
S px antes, com a porta ainda fechando, e os tiles dela (sprite do meio da
porta) eram trocados pelos do chefe. Conferido com o estado
scratch/states/armadillo_cp2.sav (checkpoint 2 da fase, segurando direita).
A porta com duas folhas na margem não é defeito: no mapa cada porta tem 32 px
e o 4:3 só mostra metade, a da beira da tela.

## Fim do mapa: preenchimento

Relato do Odin (16/12/2026): na sala do Armored Armadillo, no fim da fase, a
margem direita ficava preta. O mapa acaba ali: os tiles do BG1 e do BG2 são
$000. Com `ppu_wide_set_fill(true)` o fork do PPU procura no começo de cada
quadro, para cada plano de fundo ligado na tela principal, a partir da beira
da tela de 256, a primeira coluna da margem em que aquele plano não tem tile
(tile 0 em todas as linhas visíveis), e dali para fora lê aquele plano em
espelho, em faixas de 16 px (a parede da sala continua). Cada plano tem o
seu ponto: na sala do Launch Octopus o BG1 acaba e o BG2 (água) continua; com
a regra de "todos os planos vazios" a margem ficava com a água lisa, sem a
parede. Os sprites ficam onde estão. Antes do x = 0 do mapa a tarja continua
pintando de preto.

O X1 só liga o preenchimento jogando e numa sala travada (`locked_room`:
janela da câmera de até 64 px ou barra de vida de chefe na tela, $1F0E). Numa
fase que rola, uma coluna de buraco pode não ter tile no plano da frente e
seria tomada por fim do mapa; lá a tarja já cobre o que passa dos limites.
Conferido nas oito fases (começo de cada uma, três quadros): onde havia
faixas escuras no 4:3 largo, elas são do mapa e não mudam com o
preenchimento.

## Salas de chefe nas oito fases

Conferido em 16/12/2026 (porta, lado direito e margens), com estados no
checkpoint 2 de cada fase (`$1F81`, ver docs/context/mmx1-lentidao.md) e o X
segurando direita com vida e invencibilidade presas (`MMX_RAM_HOLD`):

| Fase | Limites da câmera na sala | Margens |
| --- | --- | --- |
| Launch Octopus | 7424 = 7424 | parede continua (preenchimento por plano) |
| Sting Chameleon | 7936 = 7936 | mapa |
| Armored Armadillo | 5120 = 5120 | parede em espelho |
| Flame Mammoth | 7680 a 7792 (sala de 368 px) | parede de fora da sala |
| Storm Eagle | 6656 a 7168 (o alto da torre rola) | céu |
| Spark Mandrill | 7424 = 7424 | mapa |
| Boomer Kuwanger | x preso em 0 (fase vertical) | já era sala travada |
| Chill Penguin | 7680 = 7680 | mapa |

O Flame Mammoth e o Storm Eagle passam da janela de 64 px e ficavam com a
margem direita preta (tarja dos limites) quando a câmera chegava ao máximo;
por isso a barra de vida do chefe ($1F0E diferente de zero) também conta
como sala travada. Na arena do Storm Eagle, as manchas preta, verde e cinza
no alto são do original: aparecem iguais no 4:3 do mesmo quadro
(`--option-at` desligando o widescreen). O Boomer Kuwanger não foi alcançado
nos testes (o truque do checkpoint não funciona na fase vertical), mas a
câmera dele não rola na horizontal. A introdução não tem barra de chefe (a
cena do Vile é uma trava com janela 0). As fases do Sigma não foram vistas.

## Tela da arma nova

Também do relato: ao receber a arma do chefe, a tela "quebrava". Depois do
chefe vencido, $00D1/$00D2 continuam 2/4; quem muda é $00D3 (com $D2 = 4: 0 e 2
READY, 4 jogando, 6 morte do X, 8 chefe vencido, $0A saída da fase) e $00D4
(com $D3 = $0A: 2 teletransporte, 4 escurecimento e a tela "YOU GET"). Com
$D3 = $0A e $D4 >= 4 a tela é de 256 pixels e as margens ficam pretas (no
widescreen elas mostravam o resto do tilemap da tela da arma). Os itens da
fase também somem com $D3 = $0A. Conferido do estado
scratch/states/armadillo_dead_6800.sav (chefe vencido com a vida dele posta
em 1 por `MMX_RAM_POKE`).

## Tela de pausa

Com $1F24 diferente de zero (tela de armas por cima da fase; o jogo para os
objetos em $80910D e $809A91) as margens ficam pretas, como fora da fase.
Antes a esquerda saía preta e a direita mostrava o fundo verde da tela de
pausa, que continua além dos 256 px.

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

Com a câmera presa numa janela estreita (max - min <= 64: a trava da abelha
na introdução, salas de chefe) ou com a barra de vida de um chefe na tela
($1F0E), não há tarja dos limites, porque o mapa
continua dos lados; só o que fica antes de x = 0 do mapa é preto. A abelha
mostrou por quê: chegando nela a janela é de 30 px e fecha sobre a câmera, e
depois de derrotá-la fica uma janela de 4 px que anda com a câmera; com a
regra antiga (só min = max) a tela virava 4:3 com tarjas por alguns
instantes. O modo de demonstração ($00D1 = 128) conta como jogo.

Na fase de introdução: até o quadro 1790 os limites são 0 (telas de título),
depois 0 a 6912 com Y preso em 256; numa transição perto do 5890, 1025 a 1541
com a câmera em 0.

## Itens da fase

Pedido do usuário em 16/12/2026: com widescreen, mostrar por fase o que
ainda falta pegar. `mmx1.widescreen.items` (padrão on; menu Melhorias > Itens
da fase), em games/mmx1/src/mmx1_items.c.

Na margem direita, espelhando a barra de vida (que fica a 9 px da borda
esquerda, de y = 12 para baixo), um emblema de 14 x 16 para cada item que
falta: coração, sub-tanque e a peça da armadura (capacete, corpo, braço ou
pernas). Os emblemas usam a moldura do emblema do X embaixo da barra de vida
(contorno, branco, chanfro cinza, nas cores de 5 bits da HUD) e glifos
próprios (o sub-tanque leva os gomos amarelos da barra). Nada é tirado da
ROM: a arte é original e desenhada na imagem larga depois da tarja
(`snes_frame_set_overlay`, que também roda nos quadros de 120 fps), com o
brilho mestre da PPU no fim do quadro, para escurecer nos fades.

Quando aparece:

- jogando ($00D1 = 2, $00D2 = 4) e na tela de pausa: a fase atual ($1F7A);
- na seleção de fases ($00D2 = 0): a fase do cursor. O $1E65 guarda a fase,
  mas não muda quando o cursor vai para a porta do centro ou para as caixas
  dos cantos; vale a posição do cursor (objeto em $0E68, x em $0E6D, y em
  $0E70): (104,40) 1, (152,184) 2, (56,88) 3, (200,88) 4, (56,136) 5,
  (104,184) 6, (200,136) 7, (152,40) 8. Em outras posições, nada;
- nunca com a barra do chefe na tela ($1F0E diferente de zero: ela ocupa o
  mesmo lugar), na demonstração, na apresentação do chefe e com margem menor
  que 24 px. Fase sem nada faltando não mostra nada.

O que cada fase tem, tirado das listas de objetos (lidas da WRAM em $7EF800
no começo de cada fase; descritores no banco $85: byte 3 = id em +$0A, byte
4 = parâmetro em +$0B). Fila 0 (tabela de rotinas em $80F320): id 11 é o
coração ($81E992, `BIT $1F9C` com o +$0B) e id 5 o sub-tanque ($81E4BB,
`TSB $1F99` com o +$0B em $81E658). Fila 3: id 77 é a cápsula da armadura
($87CA7B); a peça sai da fase pela tabela $86D362 e o bit pela $86D3D5 (na
fase 3 a cápsula é a do Hadouken, que não entra no rastreador). Os bits do
capacete e do corpo foram conferidos no código que os usa ($8386xx testa $01
ao bater a cabeça; o dano do X em $849D41 testa $04).

| $1F7A | Fase | Coração ($1F9C) | Sub-tanque ($1F99) | Armadura ($1F99) |
|---|---|---|---|---|
| 1 | Launch Octopus | $80 | – | – |
| 2 | Sting Chameleon | $08 | – | corpo $04 |
| 3 | Armored Armadillo | $02 | $20 | – |
| 4 | Flame Mammoth | $10 | $80 | braço $02 |
| 5 | Storm Eagle | $04 | $10 | capacete $01 |
| 6 | Spark Mandrill | $40 | $40 | – |
| 7 | Boomer Kuwanger | $20 | – | – |
| 8 | Chill Penguin | $01 | – | pernas $08 |

Para testar: a senha dos trajetos das fases (3475 5668 2581) já vem com
todos os itens ($1F99 = $1F9C = $FF); apague os bits na seleção, por exemplo
`MMX_RAM_POKE="3120:1F99:00,3120:1F9C:00"` com `--load-state
3114:scratch/states/stagesel_3114.sav --pad .../stage5.pad --set
mmx1.widescreen=on`.

Arte do próprio jogo nos emblemas (pedido de 16/12/2026, ainda não feito):
o repositório não pode ter arte do jogo, mas o programa pode ler da ROM do
usuário ao abrir o jogo, como o próprio jogo faz. O que já se sabe: os
gráficos ficam em pacotes comprimidos, tabela em $86:F6F7 (5 bytes por
pacote: tamanho, endereço de 16 bits e banco). A compressão é simples: a cada
8 bytes de saída, um byte de controle e um de preenchimento; bit 1 do
controle (do mais alto para o mais baixo) copia o próximo byte da entrada, bit
0 repete o preenchimento (descompressor em $80B25B; ao passar de $FFFF a
leitura vai para $8000 do banco seguinte). O pacote 147 (320 bytes) tem as
cápsulas de energia e o que parece ser o coração; o 140 (352 bytes), o 1UP e
o que parece ser o sub-tanque. Falta a montagem (quais tiles, espelhados como)
e a paleta, que só aparecem com o item de verdade na tela: criar o objeto na
fila 0 ($1628, 16 de $30 bytes) não basta, porque os tiles dele só vão para a
VRAM nas fases que têm o item.

## Falta

- Testar nas fases do Sigma (salas de chefe com barra de vida) e o modo 7
  da abertura.
- Os três nascimentos na margem (objetos que criam outros objetos).
- Itens da fase: ver os emblemas no Odin e numa fase jogada até pegar um item
  de verdade (nos testes os bits foram apagados por `MMX_RAM_POKE`).
- Preenchimento do fim do mapa: visto nas salas de chefe das oito fases. Uma
  coluna da margem só com céu de cor de fundo seria tomada por vazio; não
  aparece nas salas conferidas.

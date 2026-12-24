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
2. **Ganchos do jogo**, porque ele só prepara cenário e objetos para 256
   pixels. Desde 24/12/2026 o código é comum ao X1 e ao X2: a parte mecânica
   (cenário, surgimento, "na tela?", HUD) em games/common/mmx_wide.c e as
   regras da margem (tarja, espelhos, portas, inimigos que esperam) em
   games/common/mmx_margin.c. games/mmx1/src/mmx1_wide.c ficou com a tabela
   de endereços e o que é só do X1. Funções citadas abaixo como sendo do
   mmx1_wide.c podem estar hoje num dos dois. O X2: docs/context/mmx2-motor.md,
   "Widescreen".

## Ganchos

Os endereços são da ROM USA Rev 1. Todas as rotinas que os contêm estão em
`[recomp.exclude]` do recomp.toml, porque gancho só vale na CPU emulada.

| Onde | Rotina | O que o original faz | Com widescreen |
|---|---|---|---|
| $80B625 / $80B636 | $80B620 | coluna nova do tilemap (16 px) em câmera ou câmera+256, ao cruzar 8 px | desloca E (arredondado para 16) para fora |
| $80B668 / $80B66F | $80B668 | linha nova do tilemap: 18 metatiles (288 px) a partir de x = $00 & ~15 (x = câmera) | roda de novo começando E antes e terminando um metatile depois de E (o RTS em $80B66F volta para $80B668); ver "Linhas e a última coluna" |
| $80B667 | $80B660 | RTS do carregador de coluna | fila de colunas extras (margem nova) |
| $80B5ED | $80B5D0 e $80B5DE | "a câmera cruzou uma coluna?" | ao ligar ou alargar, ou num salto da câmera, carrega a margem (as colunas que cabem na fila) e volta para $80B5F2 |
| $80DC65 / $80DC7F | $80DC36 | coluna de surgimento dos inimigos em câmera - 32 (esquerda) ou câmera + 256 (direita) | desloca S para fora |
| $80DCC1 / $80DCC6 | $80DCDB | rolagem vertical: 10 colunas a partir de câmera - 32 | começa S antes e cobre 2S/32 colunas a mais |
| ver abaixo | seis rotinas | "objeto na tela?" | aceita S a mais de cada lado |
| $80D7AB | $80D76A | peça de sprite descartada se x + 16 >= $10F | aceita de -16-E a 255+E; fora disso desvia para SEC/RTS em $808B15 |
| $81F72B / $81F731 | $81F722 | gatilho de câmera se apaga se a caixa sai de câmera - 64 a câmera + 320 | aceita S a mais de cada lado (ver "Gatilhos de câmera") |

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

### Inimigos que mexem no mapa ao nascer

Relato do Odin (18/12/2026, Spark Mandrill): um pilar barrava o caminho no
chão, depois do poço (x ~2905, y ~900), e o vídeo da fase não tem esse
pilar. É a porta da arena do subchefe: o inimigo id 3 (x 3200, y 832), no
primeiro estado ($01 = 0, $02 = 0, $84:AE5D), chama $84:8000 (troca blocos
do mapa da fase em $7E:2000 e no tilemap) e ergue o pilar em três passos,
com o som $20. No 4:3 ele só nasce com a câmera em 2944 (coluna de
câmera + 256), com o X já dentro da arena; surgindo S px antes, nascia com o
X do lado de fora, e o pilar trancava o X fora (no 4:3 o pilar também barra).
Achado com `SMK_WATCH_WRAM=472A` (escrita do bloco $C6 em $84:80C6).

Gancho em $80D544 (`JMP ($F8DD,x)` da atualização dos inimigos, X = id * 2,
D = objeto; `snes_hook_dp` é novo nos ganchos): os ids da lista, ainda no
primeiro estado, não rodam (desvio para o RTS em $80D506) enquanto a posição
de nascimento estiver fora da faixa em que o 4:3 os criaria (colunas de
câmera - 32 a câmera + 288, linhas de câmera - 32 a câmera + 272, câmera do
surgimento em $1E4D/$1E50). Esperando, o objeto não aparece. Lista: ids 3,
20, 65 e 100, os que chamam $84:8000 ou $84:8011 no primeiro estado (lidos
no código de cada id da tabela $80:F8DD; outros chamam em estados
seguintes, com o X perto). $80D530 está em [recomp.exclude] (gen refeito,
411 rotinas; comparador por quadro sem divergências na intro, nos menus e
nas oito fases).

Conferido no estado scratch/pilar/odin.sav com o mapa e o id 3 de volta ao
começo (`MMX_RAM_POKE`): o X passa pelo lugar do pilar, a câmera entra na
arena e o pilar sobe atrás dele com a câmera em 2945, como no 4:3.
Comparação com o executável anterior (scratch/fill_reg/ab.sh, 187 capturas):
nenhuma diferença.

### Eventos que se apagam pela posição do X ao nascer

Relato do Odin (19/12/2026, Spark Mandrill, estado
scratch/miniboss/odin_1912.sav): o subchefe da arena (o id 3 de cima, a
máquina do teto com a gosma) sumiu sem explodir e as portas não abriram. Ele
não tinha morrido: estava com 27 de vida, em x 1787 (a arena vai de 3072 a
3328), voltando devagar para o X.

O subchefe é desenhado no BG2. A cada quadro, $84:B3FD prende o BG2 a ele
($1F2E = objeto; $80:D547 faz o scroll do BG2, $1E8D/$1E90, seguir o
objeto), mas só se o BG2 estiver no modo dele ($1E89 = $0C). No ataque que
estica a gosma ($84:AF6B), $84:B69F monta uma tabela a partir de $1E8D e
$84:B781 tira o x do subchefe dela (x = $12 + $0C00 - tabela). Com o BG2 no
modo de fundo ($1E89 = 2, $1E8D = $0600), o x saía ~1400 px à esquerda.

Quem põe o modo $0C é o evento id 13 da fila $1D08 ($88:EBEE, nasce em
x 3008, y 640, perto do poço): com o X entre x $0B00 e $0C20, ele escolhe o
modo do BG2 pela altura do X (alto: fundo; no corredor da arena: $0C, em
três passos que esperam $1F27) e se apaga de vez ($82:8398) quando o X passa
de $0C20. Com o X à esquerda de $0B00 ele se apaga com volta ($82:8387), mas
só renasce se a coluna ou a linha dele entrar de novo na janela de
surgimento. Surgindo S px antes, ele nascia com o X antes de $0B00 e se
apagava; se o X descia direto para o corredor da arena, o evento não
renascia. No primeiro relato do poço o usuário tinha subido o poço antes (a
linha y 640 entrou de novo e o evento renasceu), e a luta funcionou.

Gancho em $80D3AB e $80D3CC (`JSR ($F59A,x)` dos dois laços da fila $1D08,
X = id * 2, D = objeto): os ids da lista, no primeiro estado ($01 = 0), não
rodam (desvio para a instrução seguinte) enquanto a posição de nascimento
estiver fora da faixa em que o 4:3 os criaria (a mesma conta dos inimigos de
cima). Lista: só o id 13. Os outros eventos que olham o x do X ao nascer
foram lidos na tabela $80:F59A: o checkpoint (id 11) e o id 12 esperam o X
sem se apagar; os ids 19 e 29 se apagam pela checagem de "na tela?" ($82806E),
que já aceita a margem; os gatilhos de câmera (id 0) e os eventos de gráficos
(ids 21 a 26) têm os próprios ganchos. $80D39B e $80D3BC estão em
[recomp.exclude].

O estado do usuário já estava com o BG2 no modo 2. A primeira cópia
consertada (scratch/miniboss/odin_reparado.sav, 19/12) só punha o modo $0C
e o subchefe de volta ao centro: a luta ia até o fim, mas sem a gosma
(relato do Odin, 21/12/2026), porque o evento também pinta a gosma no BG2
antes do modo $0C (ver "Redesenho do BG2 (modo 6)"). A cópia de 21/12
(scratch/miniboss/odin_reparado2.sav, salva no quadro 1036) refaz os três
passos do evento com `MMX_RAM_POKE` (scratch/bubble/poke.py 1001 1018 1035):
no 1001, $1E8D = 0, $1E90 = $0400, bit 1 de $C0 apagado, $1E8B = 2,
$1E89 = 6, $1E8A = 0, $1F27 = 6 e o subchefe em x $0C80, y $0340, estado
2, 6, 0, $22 = $0C80; no 1018, $1E8D = $0100 e o modo 6 de novo; no 1035,
bit 1 de $C0 de volta, $1E89 = $1E9A = $0C e $1E88 = 0. O mapa do BG2 fica
igual ao do fluxo natural; a gosma aparece, ele explode e a arena abre.

Conferido: o estado reparado vai até o fim da luta (estado 4 e limite da
câmera de volta a 5376); a subida do poço (scratch/mandrill/odin.sav com o
up.pad) faz o evento renascer no mesmo quadro (206) que antes; 187 capturas
do scratch/fill_reg/ab.sh iguais às do executável anterior; com
`--recomp on --fibers on --compare 5`, intro, menus e as oito fases sem
divergências (gen refeito, 409 rotinas). Não reproduzido: o caminho do
começo da fase até o poço (a busca de trajeto empacou nos fios elétricos do
começo); o nascimento antecipado do evento é dedução pelo código e pelos dois
estados do Odin (na plataforma do poço e na arena, sem o evento e com o BG2
no modo 2).

## Redesenho do BG2 (modo 6)

Relato do Odin (21/12/2026, Spark Mandrill): o subchefe lutava sem a bolha
de gosma em volta. No estado do relato era o reparo incompleto (seção
anterior), mas o widescreen também estragava a gosma no fluxo natural:
metade dela sumia.

O modo 6 do BG2 ($80:DFDA, posto por $80:E018, que guarda o modo anterior
em $1E8B e põe $1F27 = 6) pinta uma tela de 256 px no tilemap: a câmera do
BG2 salta para $1E8D, $1E90 + 256 e desce 16 px por quadro até $1E90, e o
carregador de linhas de sempre pinta cada linha nova. No último passo
($80:DFFE) o modo volta ao de $1E8B e $1F27 vai a 0, antes de carregar a
última linha. O evento do subchefe (id 13, $88:EC43, EC61 e EC79) pinta a
gosma assim em duas metades, em x 0 e x $100 (y $0400), com o BG2 fora da
tela principal, e no quadro em que a segunda acaba põe o modo $0C (depois
da carga). A gosma fica nas colunas 4 a 15 do tilemap.

No quadro em que a segunda metade acaba, a camada parecia sair do mapa
fixo (modo 2 por um instante) e a margem do BG2 era recarregada com a
câmera em $100: a margem direita, de $200 a $250, dá a volta no tilemap de
512 px e caía nas colunas 0 a 9, apagando a metade esquerda da gosma. As
linhas extras da segunda metade ($150 a $270) também davam a volta.

Agora o modo 6 conta como mapa fixo para as cargas a mais
(`layer_static`): no redesenho e no quadro seguinte ao último visto no
modo 6 (`s_bg2_mode_last`, guardado em hud_before_render) o widescreen não
carrega nada no BG2. Se depois o modo for de rolagem, a margem é recarregada
como na saída do mapa fixo (`s_was_static`). Sem gancho de PC: vale também
com o recomp sem excluir nada.

Conferido: no fluxo natural (scratch/mandrill/odin.sav com
scratch/bubble/nat.pad, o evento renasce no 206 e redesenha do 249 ao 283)
o mapa do BG2 no widescreen fica igual ao do 4:3, também com
`--recomp on --fibers on`; a luta do estado reparado vai até a explosão e a
arena aberta. Na bateria de 187 capturas (scratch/fill_reg/ab.sh) mudaram
duas, do corredor do Sting Chameleon (chameleon_corridor_6000, 500 e 900):
lá o jogo também redesenha o BG2 no modo 6 antes do modo $0C (quadro 328), e
as folhas atrás da silhueta do camaleão agora batem com o 4:3 (antes não
batiam). Com `--recomp on --fibers on --compare 5`, intro, menus e as oito
fases sem divergências; ctest 5/5.

## Bolha do subchefe antes da luta (Spark Mandrill)

Relato do Odin (24/12/2026): indo para a arena do subchefe da gosma, a bolha
dele já aparecia no canto direito, vazia e parada na tela enquanto o cenário
andava. O evento id 13 pinta a gosma no BG2 quando o X desce para o corredor
da arena (seção anterior) e deixa o BG2 estacionado em x $100, y $0400, no
modo $0C, até o subchefe se prender a ele (câmera em ~2986). O tilemap dá a
volta em 512 px e a gosma (x 33 a 110) cai em x 289 a 366 da tela: logo fora do
4:3, mas dentro da margem direita.

Na fase 6 ($1F7A), com o BG2 nessa posição e nesse modo (`goo_parked`), o BG2
não é desenhado nas margens (`ppu_wide_set_margin_hide`, novo no fork do PPU);
a área de 256 px não muda. Vale um quadro a mais depois que a posição muda,
porque com "Sem lentidão" a RAM pode andar antes da PPU.

Os estados antigos (scratch/pilar, scratch/miniboss) não mostram o defeito: o
subchefe já estava ativo ou o BG2 parado em outra posição. Para reproduzir:
scratch/goo/nat.sh, que parte de scratch/mandrill/odin.sav com o pilar e o
subchefe de volta ao começo (scratch/goo/poke.txt) e desce o poço.

## Zero preso fora da tela (primeira fase do Sigma)

Relato do Odin (24/12/2026): na primeira fase do Sigma, nenhum controle
funcionava depois da conversa com o Zero. O X fica paralisado ($0BAA = $1E)
até o Zero (inimigo id 51, $88:A382) sair da tela: no último estado
($88:A4E6) ele corre para a direita a 4 px por quadro e, quando $8280B4 o dá
como fora da tela (+$0E = 0), chama $84A003, que devolve o controle. No 4:3
isso acontece em x 288. Há um degrau no chão adiante, e o Zero para nele em
x 379. A folga S do widescreen é múltipla de 32: com margem até 64 px o limite
é 352 e a cena termina; de 65 em diante (16:9 com pixel quadrado dá 71) é 384,
atrás do degrau, e a cena nunca acabava. Headless usa margem 64 por padrão,
então os testes não mostravam: para imitar uma tela 16:9 use
`--set mmx1.widescreen.extra=71`.

No gancho das checagens (`zero_blocked_offscreen`), o id 51 além da borda do
4:3 e com parede ao lado (+$2B, bits 0 e 1) conta como fora da tela. A marca é
a da colisão do quadro anterior: o jogo anda, checa e só depois colide
($8491BE), então comparar o x com o de antes não serve. Em x 379 ele já está
fora da imagem com margem 71; na máxima (96) ainda aparecem uns pixels do
cabelo na beira quando ele some.

## Gatilhos de câmera

Relato do Odin (16/12/2026, fase do Chill Penguin): onde a fase desce ou sobe
para outra seção, a câmera não acompanhava com o widescreen; descendo, o X
saía por baixo da tela e morria como num buraco; subindo, sumia por cima.

Os limites da câmera da seção ($1E5E/$1E60 em x, $1E68/$1E6E em y, que a
rotina da câmera em $80DDDB leva aos poucos para $1E56-$1E5C; nesse código a
página direta é $1E48) mudam por objetos gatilho ($81F6AB). Cada um tem uma
caixa (tabela por fase em $E4E2, banco do objeto: x direito, x esquerdo, y de
baixo, y de cima e a lista de valores a gravar, via $ECD0) e, enquanto o X
está dentro dela, grava os limites novos. Os gatilhos surgem pela lista da
fase, como os inimigos, e em $81F722 se apagam ($828387) se a caixa sai de
câmera - 64 a câmera + 320 em x (ou em y). Essa checagem não segue o padrão
das seis de "objeto na tela?": surgindo S px além da beira, o gatilho se
apagava no mesmo quadro, e a coluna dele já tinha passado.

Os ganchos em $81F72B (A = câmera - 64, vira câmera - 64 - S) e $81F731
(câmera + 320 - S, vira câmera + 320 + S) alargam a janela em x. Em y nada
muda: o surgimento por linhas não é deslocado. Achado com uma vigia de
escrita no $1E6F (no stage8.pad sem widescreen o alvo de baixo vai de 1024
para 1280 em x ~1575; com widescreen ficava 1024 e o X morria em y 1280).
Conferido nos oito stageN.pad com `MMX_PC_TRACE=81F6DA,81F76D` (nascimento e
fim de cada gatilho): com o widescreen nenhum gatilho some no quadro em que
nasce. A caixa só age com o X dentro, então viver mais tempo não muda nada.

## BG2 fixo (nuvens do Storm Eagle)

Relato do Odin (17/12/2026): na fase do Storm Eagle, uma faixa do céu
"bugava" junto com a passagem das nuvens, e no começo da luta havia um pedaço
de cenário solto. A câmera do BG2 tem modos ($1E89, índice da tabela
$80DF08, rotina $80DEDB). No modo 12 a rotina é só um RTS: a fase move as
nuvens por conta própria (a câmera do BG2 anda e às vezes dá a volta) e o BG2
é um mapa fixo posto inteiro de uma vez; o jogo nunca carrega colunas nem
linhas do mapa da fase nele (conferido com `MMX_PC_TRACE` em $80B5D0,
$80B5DE, $80B660 e $80B668: só há cargas entre $B5D0 e $B5DE, as do BG1).
As cargas a mais do widescreen (salto de câmera, margem, colunas e linhas)
gravavam no BG2 pedaços de outra parte do mapa (pista, grama, escuro), que
ondulavam com as nuvens, inclusive no meio da tela. Com $1E89 = 12 nada é
carregado no BG2 (`layer_static`): o mapa fixo dá a volta e cobre as margens.

Conferido com estados nos checkpoints 1 e 2 da fase 5 feitos sem widescreen
(scratch/states/eagle_cp1_no.sav e eagle_cp2_no.sav, quadro 4780; os
_ws.sav foram feitos com ele ligado e já têm lixo no tilemap): a subida com
as nuvens e a arena até a luta ficam sem lixo, e no começo da luta a área de
256 px é igual à do original.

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
A porta com duas folhas na margem não era defeito (no mapa cada porta tem 32
px e o 4:3 só mostra metade, a da beira da tela); desde 18/12/2026 a tarja
do corredor esconde a folha de fora ("Corredor antes do chefe").

### Gráficos antes do evento (cápsula do Flame Mammoth)

Relato do Odin (18/12/2026): da beirada do poço na fase do Flame Mammoth, a
cápsula do braço aparecia "toda quebrada" na margem direita. Ela fica atrás
da parede, numa sala aonde se chega por cima; a câmera não passa de 2040 ali
e o 4:3 nunca a mostra desse ponto. Com o surgimento S px antes ela nasce
(fila 3, id 77, grupo 37), mas o evento que carrega o grupo dela é da sala
dela e não dispara. O inimigo recebe ao nascer ($82827D) a base +$18 =
$7F8200[g] e a paleta +$11 = $7F8300[g], com g no segundo byte de
$86:A5E4 + (id - 1) * 2. A tabela não diz se o grupo está na VRAM: base 0 é
válida (um grupo no tile $100 grava 0, como o 69 na fase 4), e um grupo de
outra fase deixa o valor dele.

Por isso as cargas são acompanhadas. A rotina de carga de um grupo
($80B15B, `STA $7F8200,X` em $80B22D com X = g e A = tile) saiu do código
gerado (`[recomp.exclude]`, gen refeito com 412 rotinas) e tem um gancho:

- a primeira carga do READY ($D1 = 2, $D2 = 4, $D3 < 4: começo da fase ou
  volta depois da morte) zera a lista; cada carga marca o grupo com um
  número de ordem e guarda a base e a paleta que estavam na tabela;
- uma varredura por quadro (antes do desenho da PPU) vê quem nasceu em cada
  vaga da fila 3. O inimigo pode nascer quadros antes de ser desenhado (a
  cápsula nasce fora da área dos sprites), então a decisão fica para o
  primeiro desenho ($80D6A7);
- no primeiro desenho, se o grupo não carregou desde o READY e o inimigo
  ainda tem a base e a paleta da tabela, as peças dele que cairiam na margem
  são descartadas no gancho de $80D7AB (só o que o 4:3 mostraria). Quando o
  grupo carrega, ele recebe a base e a paleta como se nascesse naquela hora
  (só se não trocou a base). Se o grupo carregou entre o nascimento e o
  primeiro desenho, recebe na hora;
- inimigo que troca a base ou a paleta logo depois do init não é tocado (id
  45 na fase 8: grupo 75 nunca carregado, paleta própria);
- sem ter visto o READY (boot direto num save state, ou depois de carregar
  um estado: `mmx1_wide_after_load`) nada é tocado.

Uma primeira versão tratava "base 0" como "não carregado" e escondia na
margem inimigos normais das fases 2, 3, 4 e 8 e da introdução. Com a regra
atual, nos trajetos `stage1.pad` a `stage8.pad` e no intro.pad com widescreen
nada é escondido; na beirada do Flame Mammoth só a cápsula. A correção depois
da carga não foi vista acontecer (nenhum trajeto leva à sala da cápsula).
Para testar: do scratch/states/stagesel_3114.sav, scratch/odin18/cap_full.pad
com `MMX_RAM_HOLD="0BCF:10"` e `MMX_RAM_POKE="3120:1F99:00,3120:1F9C:00,4250:0BAD:6C,4250:0BAE:07,4250:0BB0:40,4250:0BB1:02"`,
quadro 4790.

## Modo 12 que carrega o BG2 (navio do Launch Octopus)

Relato do Odin (18/12/2026): na máquina do fim da fase do Launch Octopus, um
barco "todo quebrado" na margem direita. É o navio da superfície, no BG2 em
modo 12 ($1E89). Diferente do Storm Eagle, aqui o jogo carrega o BG2 pelos
carregadores de colunas e linhas de sempre (entradas $81 e $80 da fila da
VRAM com destino em $5800-$5FFF, vistas com `MMX_RAM_DUMP` em $7EF000), só
na largura do 4:3. Como "modo 12 = mapa fixo" (`layer_static`) desligava as
cargas a mais no BG2, a margem guardava o que sobrou: na superfície o navio
acabava num corte reto, com um toco verde solto, e lá embaixo, na máquina,
ficavam pedaços velhos do navio.

Agora o BG2 em modo 12 só é fixo enquanto o jogo não carregou nada nele
(`s_stage_streams`, marcado nos ganchos das colunas e das linhas do próprio
jogo, só jogando: a apresentação do chefe também usa o modo 12 e carrega o
BG2). A marca se apaga a cada quadro fora do modo 12 ou fora da fase. Ao
deixar de ser fixo, a margem da camada é recarregada (`s_was_static`): a
câmera dela pode ter saltado sem que `s_cam_known` visse. No Storm Eagle (do
eagle_cp1_no e do eagle_cp2_no, andando até a luta) o jogo nunca carrega o
BG2 e nada muda. Estados: scratch/states/octopus_machine_ws_9100.sav (X na
máquina, com widescreen) e octopus_ship_43_9200.sav (4:3, superfície).

Uma primeira correção (a PPU sem repetir o BG2 na vertical na margem, no fork)
escondia o sintoma da máquina; com a causa corrigida ela não mudava nenhum
pixel nas cenas conferidas e saiu.

## Colunas da fila e o $02

Visto em 18/12/2026: no começo da fase do Launch Octopus, com widescreen, um
bloco azul liso aparecia no céu (BG2) quando o jogo saía do READY e depois
rolava até o meio da tela. A fila de colunas do widescreen
(`on_stream_check`: preencher a margem, ou recarregar depois de um salto)
chama o carregador de colunas ($80B660) várias vezes seguidas, com $00 = x e
$02 = y. O carregador usa $02 como rascunho e não o devolve: só a primeira
coluna de cada lado saía certa, e as outras vinham de 256 px mais abaixo no
mapa (água lisa). Agora o y fica guardado (`s_col_y`) e volta a $02 antes de
cada coluna. Vale para o BG1 também (salto da câmera do Armored Armadillo).
Conferido forçando o preenchimento do BG2 no meio do começo da fase: antes o
bloco, depois o céu certo.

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

O X1 só liga o preenchimento jogando e na sala do chefe (`boss_room`: barra
de vida de chefe na tela, $1F0E, ou sala travada cujo limite esquerdo $1E56 é
o da sala do chefe daquela fase, `k_boss_room_x`). Antes valia para qualquer
sala travada: na vala do segundo robô de perfuração do Armored Armadillo (uma
sala travada no meio da fase) a margem virava espelho e mostrava água e pedra
onde a pedra devia ir até em cima (relato do Odin, 16/12/2026). Numa
fase que rola, uma coluna de buraco pode não ter tile no plano da frente e
seria tomada por fim do mapa; lá a tarja já cobre o que passa dos limites.
Conferido nas oito fases (começo de cada uma, três quadros): onde havia
faixas escuras no 4:3 largo, elas são do mapa e não mudam com o
preenchimento.

### Fim do mapa no limite da câmera (fora da sala do chefe)

Relato do Odin (18/12/2026, Launch Octopus, limite direito 6144, câmera
nele): a margem direita era tarja; sem ela, só a água lisa do BG2 (o BG1
acaba no limite, tile 0). O preenchimento agora pode ser ligado por lado
(`ppu_wide_set_fill_sides`, novo no fork do PPU). O X1 liga o lado em que a
margem passa do limite da câmera (sala que rola; não na sala do começo, que
tem o espelho, nem em sala travada). Se o BG1 fica vazio desde o limite (até
8 px depois), `mmx1_wide_bars` não põe a tarja desse lado e a parede continua
em espelho (faixas de 16 px, os outros planos como são). Se há outra coisa
além do limite, a tarja continua. A varredura só aceita colunas vazias a
partir do limite (`ppu_wide_set_fill_limits`, x da tela de min - câmera e
max + 256 - câmera, com 8 px de folga): um buraco do mapa entre a beira da
tela e o limite (poço com céu) é mapa de verdade e não vira espelho (risco
apontado pela sessão do espelho do começo; com a trava, as capturas ficaram
iguais). Nas oito fases e na introdução (150
capturas, a cada 300 quadros) só a fase 8 muda, em 7200 e 7500 (parede de
canos à direita, antes tarja). Estado: scratch/octo_fundo/odin.sav;
andando para longe do limite e voltando, com 120 fps, sem quadro com a
margem preta.

### Paredes pela grade de telas (segunda metade do Spark Mandrill)

Revisão de 24/12/2026, a pedido do usuário ("tava meio estranha no widescreen").
Daqui em diante a seção "Sala estreita", logo abaixo, só vale nas outras fases.
Defeitos vistos, do segundo poço à arena:

- um bloco cor-de-rosa (telas vazias do mapa, com lixo) na chegada ao segundo
  poço, em x 5632;
- tarja azul-escura na queda para o corredor de baixo;
- escada e pilares duplicados no poço e na sala do subchefe, onde a margem
  espelhava a sala inteira.

`side_walls` (games/mmx1/src/mmx1_wide.c, gancho novo de `MmxMarginGame`) lê a
grade de telas do BG1 ($7E:E800, 32 por linha, 0 = vazia) nas linhas em que a
câmera está. Com tela vizinha, a margem mostra o mapa de verdade; sem ela, a
parede da beira continua, repetindo os 16 px dela (`WALL_STRIP`,
`ppu_wide_set_map_edge_period`). A regra substitui a sala estreita e a tarja com
a câmera entre x 2560 e 6816 (`SHAFTS_FROM`, `SHAFTS_TO`). Dali em diante a
margem já chega à porta do chefe, e a tarja continua, como nas outras fases: sem
ela a porta aparecia dobrada. No BG2, os canos acabam em x 2944 e o cenário do
trecho final em 3712; a emenda também vira beira.

Conferido por imagem, da entrada à sala do chefe, com margem 71, em 4:3 e com as
opções do Odin (120 fps, scanlines, luz, profundidade e sombra) nos três save
states do usuário (`antes-do-pilar`, `antes-do-subchefe`, `sem-bolha`).

### Lâmpadas dos vaga-lumes (trechos escuros do Spark Mandrill)

A luz dos vaga-lumes (inimigo $37) é uma janela da PPU, com uma beira por linha
via HDMA. O jogo calcula as beiras de 0 a 255 ($87:A7F6), então na tela larga a
lâmpada ficava apagada na margem direita, solta do vaga-lume na esquerda e
cortada no fim do 4:3. games/mmx1/src/mmx1_lamp.c refaz as beiras sem corte, com
quatro ganchos ($87:A6B2, A7F6, A835 e A8B0; a rotina não é recompilada), e
entrega uma linha por vez à PPU (`ppu_wide_set_window_lines`, agora por janela).
Achar a tabela que está na tela (o jogo alterna duas) é de
games/common/mmx_window.c, o mesmo código dos fachos do Cx4 no X2 e no X3.
Depois que o vaga-lume sai pela esquerda, a luz se fecha numa faixa que cruza a
tela: é do jogo, igual em 4:3.

### Sala estreita (poço do Spark Mandrill)

Relato do Odin (18/12/2026, Spark Mandrill, câmera em x 2816 com os dois
limites iguais, y entre 512 e 768): sala travada não tem tarja, e as
margens mostravam outros trechos do mapa. À esquerda, um recorte roxo no
meio do bloco verde; à direita, o corredor seguinte, que parecia uma porta
por onde o X não passava (no 4:3 a parede direita também barra; o caminho é
para cima, pulando na parede). Agora `narrow_room` (limites iguais num
múltiplo de 256, fora da sala do chefe, do começo e do fim do mapa e do
corredor com porta nas duas beiras) liga as beiras do BG1 em min e
max + 256, e as duas margens mostram o poço refletido. O fim do mapa fica de
fora porque na torre do fim do Boomer (x 1536) o lado esquerdo é a mesma
torre, cenário de verdade; com a regra ali, ela aparecia duas vezes. A
trava da abelha na introdução (janela de 30 e de 4 px) não cai na regra.
Conferido: estado scratch/mandrill/odin.sav (andando, subindo pela parede e
com o quadro do meio do 120 fps); comparação com o executável anterior nas
oito fases, na introdução, em cinco estados de corredor e sala de chefe e
nos estados do Boomer e do Octopus (187 capturas): só o poço muda.

## Começo da fase: espelho

Pedido do usuário (18/12/2026): no começo de cada fase a margem esquerda
era uma tarja preta (o que fica antes do limite esquerdo da câmera é fora do
mapa). Agora ela mostra o começo da fase refletido, como nas salas de chefe.

- `map_start_room` (games/mmx1/src/mmx1_wide.c): o limite esquerdo $1E56 está
  no começo do mapa (abaixo de 64). Ele é 0 na maioria das fases e 16 no
  Launch Octopus e no Flame Mammoth, que escondem os primeiros 16 px. Uma
  sala que começa mais adiante tem outro trecho do mapa à esquerda, e ali a
  tarja continua.
- `ppu_wide_set_map_edges` (fork do PPU): por plano, o x do mapa onde começa
  (e, se pedido, onde acaba) a imagem. Fora dele o plano lê o lado de dentro
  em espelho, refletido inteiro, sem as faixas de 16 px da sala do chefe (no
  começo das fases as faixas repetiam o mesmo pedaço; refletido, a árvore, o
  pilar ou a torre da beira aparecem duplicados, como num espelho). O x da
  tela sai da rolagem de 10 bits da PPU, com os bits de cima da câmera do
  jogo ($00B4 no BG1, $1E8D no BG2): vale também no quadro do meio do 120 fps,
  com a rolagem interpolada.
- BG1 começa em $1E56; BG2 começa no x = 0 dele, mas nunca antes da beira do
  BG1 (a paralaxe deixaria uma faixa do BG2 fora do mapa). O BG2 no modo 12
  (mapa fixo das nuvens) fica de fora: ele já dá a volta.
- Boomer Kuwanger: a fase é vertical, com a câmera presa em x 0 (sala
  travada). Além do começo, o fim da tela de 256 também vira espelho ($1E58 +
  256). Ali o tilemap tem tiles pretos, não tile 0, e o preenchimento por
  vazio não pegava. A escada da parede da direita aparece refletida na margem
  (é cenário; o X não chega lá).
- A tarja da esquerda não é posta nessas salas (`mmx1_wide_bars`).
- Fim do mapa à direita (`map_end_room`, tabela `k_map_end_x` por fase, só o
  Boomer Kuwanger conferido: 1792, 7 telas). Numa sala cujo limite direito
  $1E58 + 256 chega ao fim do mapa, o BG1 (e o BG2, fora do modo 12) espelha
  dali para fora e a tarja da direita não é posta. Relato do Odin de
  18/12/2026: na parte de fora da fase do Boomer (plataforma vermelha com o
  céu; limites 1280 a 1536) a margem direita era preta. Sem a tarja ela
  continuava preta: o mapa acaba ali, em tiles pretos. Sem sala de começo, o
  começo passado ao PPU fica bem longe (-0x100000), para não espelhar antes
  do limite esquerdo no meio da fase. Estado: scratch/boomer_dir/odin.sav
  (salvo no Odin). Conferido andando para a esquerda e voltando (a margem
  passa do mapa de verdade ao espelho) e no começo da fase (stage7.pad,
  imagens iguais às de antes).

Conferido nas oito fases e na introdução (stageN.pad e intro.pad, quadros
da chegada até a câmera passar da margem), no quadro do meio do 120 fps
(stage8.pad, 4150, câmera andando) e num checkpoint com limite em 2304
(penguin_cp1), que continua com a tarja. Só muda a imagem (ctest 5/5).

## Salas de chefe nas oito fases

Lado da porta (relato do Odin de 18/12/2026, sala do Boomer Kuwanger): à
esquerda do limite da câmera ficavam o corredor e a folha de fora da porta de
entrada (a porta, que depois de fechar é cenário, parecia dobrada). O usuário
escolheu a sala refletida ali (entre tarja preta e reflexo). Na sala do chefe
(`boss_room`) o BG1 tem beira do mapa no limite esquerdo ($1E56) e o reflexo
pula a folha de dentro (`ppu_wide_set_map_edge_skip`, 16 px, novo no fork do
PPU): o 4:3 mostra a folha de dentro e a margem, a parede da sala. Enquanto a
porta ainda é objeto (fechando), ela é desenhada com a regra do 4:3 (só a
folha de dentro). A direita continua com o preenchimento ou, no Boomer, com o
fim do mapa. Conferido entrando nas salas do Chill Penguin (penguin_cp2) e do
Armored Armadillo (armadillo_cp2) segurando direita; corredores e começo do
Boomer iguais aos de antes. A sala do Boomer não foi conferida no PC (falta
um estado ali); a do Boomer só conta como sala do chefe com a barra de vida
na tela.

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
como sala travada. As manchas preta, verde e cinza no alto da arena do
Storm Eagle não eram do original, ao contrário do que foi anotado antes:
apareciam também no 4:3 porque o teste desligou o widescreen no meio do jogo
(`--option-at`), com o lixo já gravado no tilemap. Ver "BG2 fixo" abaixo.
Para conferir se algo é do original, use uma partida (ou um save state) que
nunca ligou o widescreen. O Boomer Kuwanger não foi alcançado
nos testes (o truque do checkpoint não funciona na fase vertical), mas a
câmera dele não rola na horizontal. A introdução não tem barra de chefe (a
cena do Vile é uma trava com janela 0). Das fases do Sigma só o começo da
primeira foi visto.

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

Segundo relato do Odin (16/12/2026): na tela "YOU GET", uma faixa preta de
16 px cortava o X ao meio. O jogo monta essa tela com o carregador de linhas
da fase ($80B668), e a segunda linha extra do widescreen gravava colunas
vazias do mapa nas colunas 42 e 43 do BG1 (x 80 a 95 da tela, com a rolagem
em 256). Com $D3 = $0A e $D4 >= 4 as cargas a mais (linhas, colunas e
margem) não rodam mais (`stage_exit_screen`).

## Game over

Na tela de senha depois de um game over, $D2 = $0A (não 4), com $D1 = 2. A
regra antiga ($D2 >= 4) contava como jogo e as margens mostravam o fundo
verde da tela de senha. Agora só $D2 = 4 é jogo.

## Tela de pausa

Com $1F24 diferente de zero (tela de armas por cima da fase; o jogo para os
objetos em $80910D e $809A91) as margens ficam pretas, como fora da fase.
Antes a esquerda saía preta e a direita mostrava o fundo verde da tela de
pausa, que continua além dos 256 px.

Na pausa o cenário que brilha (`mmx1.visual.glow_scenery`) fica desligado: os
ícones das armas usam índices da CGRAM do catálogo da fase e brilhavam
(relato do Odin, 18/12/2026, fase do Flame Mammoth). Ver
docs/context/mmx1-brilho.md, "Cenário que brilha".

## Fila de cópias para a VRAM

O carregador de colunas e o de linhas não escrevem na VRAM: põem as cópias
numa fila em $7EF000 (índice em $00A5: cabeçalho de 4 bytes e os tiles), que
o NMI descarrega por DMA ($80B9F3). Se o índice passa de $0800, o NMI fica
preso num laço sem fim ($80BA45: `CMP #$0800; BCS *`) e o jogo trava (tela
preta; logo depois a RAM vira lixo). Uma coluna de 16 px custa $88; uma linha
de 288 px, $A0. O original chega a $0280 (duas linhas de cada camada no
READY); com o widescreen, as linhas extras triplicam isso para $0780.

No checkpoint 2 da fase do Armored Armadillo (corredor do chefe), a primeira
rolagem depois do READY carregava a margem inteira das duas camadas (6
colunas cada) junto com as linhas e passava de $0800: o jogo travava. Agora
toda carga a mais tem orçamento (`vram_queue_room`): a margem é carregada só
com as colunas que cabem, deixando lugar para a coluna e a linha (com as
extras) das camadas que ainda vão carregar no quadro, e o resto fica para os
quadros seguintes; num quadro em que a câmera cruzou uma coluna, a coluna do
jogo vem primeiro. Se uma linha extra não cabe, ela não roda e a margem da
camada é recarregada por colunas. Medido nas oito fases (stageN.pad) e na
introdução: só a carga inicial da margem é dividida (5 colunas e mais 1 no
BG1, 4 e mais 2 no BG2); nenhuma linha extra é cortada.

## Salto da câmera

Na queda para a seção de baixo do Armored Armadillo a câmera vai de x 7936,
y 1581 para 256, 2053 num quadro. O jogo não recarrega nada: no tilemap de
512 px as duas posições caem no mesmo lugar e as duas telas de 256 px são
escuras, mas as margens ficavam com os tiles da área de antes até as linhas
novas as cobrirem. Num salto de mais de 64 px (`CAMERA_JUMP`) em x ou y da
camada, `on_stream_check` recarrega a margem dela inteira, pelas colunas, com
o mesmo orçamento da fila. Reproduzido com scratch/ws5/arm/s5120.sav
segurando direita (queda no quadro 5225).

Só conta como salto se a carga daquela camada rodou até 8 quadros antes. As
cargas param enquanto o jogo monta a fase e mostra o READY (ele mesmo põe a
tela no tilemap), e na primeira carga depois disso as câmeras parecem
saltar: na fase 1, o BG2 vai de 0,256 para 8,591. (O bloco azul no céu que
se via ao recarregar dali vinha do $02 estragado entre as colunas da fila:
ver "Colunas da fila e o $02".) Os quadros vêm de $0B9E, que soma 1 em todo
quadro (8 bits, acumulado em 32 bits a cada quadro desenhado e a cada
carga). A câmera anterior que o jogo guarda para a camada ($1FA7/$1FA9) não
serve para isso: na queda e na montagem da fase ele a iguala à nova.

## Linhas e a última coluna

A linha original carrega 18 metatiles a partir de câmera & ~15: a tela e mais
um metatile, que cobre a câmera parada no meio de um. A segunda linha extra
terminava em câmera & ~15 + 336, e a tela larga (E = 71) vai até câmera +
326: com câmera & 15 >= 10 a última coluna de 16 px da direita ficava fora.
As colunas carregam a altura inteira do tilemap (256 px), então isso só
aparece se a câmera sobe ou desce mais de uns 32 px parada nessa posição: as
linhas novas não chegavam àquela coluna, o pedaço velho (16 px de largura)
ficava e depois rolava para o meio da tela (terra sobre o trilho no Armored
Armadillo, relato do Odin, 16/12/2026). Agora a segunda linha extra vai um
metatile além de E. Para conferir: rodar o mesmo trajeto com extra 71 e 96
(o surgimento é o mesmo, S = 96) e comparar o tilemap na área visível do 71
(scratch/ws5/stale/check.py, com um despejo da VRAM por quadro que não fica
no código).

## Corredor antes do chefe

Relato do Odin (16/12/2026): no corredor entre as duas portas, as margens
mostravam céu e cachoeira de um lado e mata do outro. O corredor é uma sala
travada (min = max), em que o mapa continua dos lados, mas além das portas
ficam as salas vizinhas, com gráficos de outro trecho. As portas são objetos
da fila de itens ($1628, id 7) e cada uma ocupa de x - 8 a x + 24; o 4:3
mostra metade de cada. Com uma porta em cada beira da sala travada, a tarja
começa na beira de fora de cada porta (`door_bars`): as duas folhas aparecem
inteiras e o corredor fica fechado. Na sala do chefe só há a porta de entrada,
que some depois de fechar, e lá não há tarja (a margem não muda de repente).
Conferido com scratch/states/armadillo_cp2.sav segurando direita até a luta.

Relato do Odin (17/12/2026, corredor do Chill Penguin): "porta duplicada",
com o cenário de fora além das portas. Entrando pela porta (e não
renascendo no checkpoint dentro do corredor, como no teste do Armadillo), a
porta de trás só é objeto enquanto fecha (16 px mais para dentro); depois
vira cenário e o objeto some, e com uma porta só a tarja não era posta.
Agora `door_bars` lembra a porta vista em cada beira enquanto os limites da
câmera forem os mesmos, e a beira de fora de cada porta sai dos limites
(min - 16 e max + 272); enquanto a porta fecha, vale a maior das duas.
Conferido com scratch/states/penguin_corridor_door.sav (X levado por RAM até
antes da porta, a partir do checkpoint 1) e penguin_cp2.sav. As duas folhas
de cada porta continuam aparecendo: é a porta inteira do mapa.

Relato do Odin (18/12/2026, corredor do Boomer Kuwanger): as duas folhas de
cada porta ("duas portinhas") ficavam feias; o usuário pediu para tirar. A
tarja agora começa onde o 4:3 acaba, no meio de cada porta (min e max + 256):
só a folha de dentro aparece, como no original, e as margens do corredor
ficam pretas. A porta fechando (objeto 16 px para dentro) tem a beira de fora
nesse mesmo ponto. Conferido com armadillo_cp2, penguin_cp2,
penguin_corridor_door e chameleon_corridor_6000.

## Efeitos no jogo

- O jogo muda (objetos ficam vivos na margem), e os trajetos gravados (pads)
  deixam de valer. A comparação por quadro e os trajetos de regressão rodam
  com o widescreen desligado.
- Antes do início da fase (câmera presa no começo) a margem esquerda é fora
  do mapa: mostra o começo da fase em espelho ("Começo da fase: espelho").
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
da fase). O desenho e a animação ficam em games/common/mmx_items.c (comum ao X3
desde 24/12/2026); a tabela das fases do X1, em games/mmx1/src/mmx1_items.c.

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

## Mudanças que vieram com o X2 (24/12/2026)

Correções no código comum, que valem também para o X1:

- **Blocos do mapa trocados pelo jogo** (gancho em $848137, rotina $848107 em
  `[recomp.exclude]`): um bloco mudado na margem agora também vai para a tela.
  Antes só ia o que estava perto do 4:3.
- **BG3 com objetos ou texto**: uma linha do BG3 com tile vazio não se repete
  na margem (`ppu_wideFindSparse`). Água e céu continuam dando a volta.
- **Janela de 1 pixel na beira** conta como fechada na tela larga
  (`ppu_inWindow`).
- **Tremor de tela**: o espelho da beira do mapa aguenta a câmera até 16 px
  fora do limite.
- **Barra de vida sobre a tarja debaixo d'água**: a marca da HUD agora vale
  também com o BG3 na frente.
- **HUD**: detecção mais exata (docs/context/mmx1-hud.md).

As 296 imagens de regressão do X1 em widescreen (introdução e oito fases)
ficaram iguais às de antes da mudança.

## Mudanças que vieram com o X3 (24/12/2026)

- **Trecho acelerado** (docs/context/mmx1-lentidao.md): as cargas a mais das
  margens não tiram mais tempo da lógica do jogo. É a única diferença do X1 em
  widescreen: o jogo fica mais perto do 4:3, e as cenas mudam de instante.
- **Primeiras linhas apagadas**: as margens tomam as beiras da primeira linha
  acesa (`fillPending` no ppu.c).
- **Soma de cor com a tela apagada pela janela**: não é mais dividida por dois.
- **Saída da fase**: a sala do chefe escurece larga antes da tela da arma nova.
- **Emblemas** dos itens em games/common/mmx_items.c.

Conferido contra o executável de antes, no X1 e no X2: em 4:3, 684 arquivos de
RAM e imagem e 42 capturas em janela com todos os efeitos visuais, tudo igual.
Em widescreen sem lentidão (em que o trecho acelerado não muda nada), as
102 imagens são iguais e a RAM só difere em restos de pilha.

## Falta

- Testar nas fases do Sigma, depois do começo da primeira (salas de chefe com
  barra de vida; outras cenas em que alguém sai andando da tela), e o modo 7
  da abertura.
- Os três nascimentos na margem (objetos que criam outros objetos).
- Gráficos antes do evento: a correção depois da carga do grupo não foi vista
  acontecer; só o descarte na margem.
- Itens da fase: ver os emblemas no Odin e numa fase jogada até pegar um item
  de verdade (nos testes os bits foram apagados por `MMX_RAM_POKE`).
- Preenchimento do fim do mapa: visto nas salas de chefe das oito fases. Uma
  coluna da margem só com céu de cor de fundo seria tomada por vazio; não
  aparece nas salas conferidas.

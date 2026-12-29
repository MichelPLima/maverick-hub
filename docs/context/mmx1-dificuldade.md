# X1: dificuldade

Estado em 15/12/2026. Opção `mmx1.difficulty` (menu Jogo > Dificuldade),
padrão `normal`. Código em
games/common/mmx_diff.c (comum ao X2 e ao X3), com os endereços do X1 em mmx1_game.c.
O X4 usa os mesmos níveis, com ganchos próprios em games/mmx4/src/mmx4_diff.c
(docs/context/mmx4-motor.md, "Dificuldade").

| Valor | No menu | Dano no X | Dano nos inimigos |
|---|---|---|---|
| very_easy | Muito fácil | 1/3 | 3x |
| easy | Fácil | 1/2 | 2x |
| normal | Normal | original | original |
| hard | Difícil | 2x | 1/2 |
| nightmare | Pesadelo Maverick | morre no primeiro dano | 1/2 |

Muda na hora, também no meio da fase.

## Dano no X

Duas rotinas tiram vida do X: `LDA $0BCF; AND #$7F; SEC; SBC $0000;
STA $0BCF` em $849D50 e $849F59. O dano já está
em $0000, cortado pela metade se o X tem a armadura do corpo ($1F99 bit 4).
Zero ou menos mata. O gancho fica no LDA e muda $0000: multiplica e divide,
guardando o resto (com 1/3, três danos de 1 tiram 1 de vida, em vez de nada);
no Pesadelo, $0000 = $7F.

$849D07 começa com uma checagem da SRAM em $700505 (parece antipirataria):
fica como está.

## Dano nos inimigos

$849E6E: `LDA $27; AND #$7F; SEC; SBC $EF37,y` (vida do objeto, X = objeto;
tabela de dano da arma contra o inimigo no banco de dados atual). Dano 0 é
"não sofre"; com o bit 7, a rotina trata à parte (ex.: imune, reflete). Nos
dois casos o gancho não mexe. Nos outros, o gancho em $849E73 (o SBC) lê o
dano da tabela, calcula o dano novo (com resto por objeto, para 1/2 não virar
zero) e acerta A para que o SBC do jogo dê o resultado certo. Os objetos são
os do tipo 3 ($0E68, 15 de $40 bytes).

O dano novo nunca passa da vida do inimigo (zero já mata: `BMI`/`BEQ` em
$849E76). A conta é de 8 bits: até 16/12/2026 um dano grande multiplicado
(o carrinho com espinhos da fase do Armored Armadillo, relato do Odin) dava a
volta, o resultado do SBC saía positivo e o inimigo não morria. Conferido no
primeiro passeio de carrinho (estado scratch/states/armadillo_start_3699.sav,
pulo no carrinho no quadro 4350): no Muito fácil, com e sem widescreen, os
avestruzes morrem como no Normal; antes sobreviviam.

As rotinas $849E15 e $849F2F estão em `[recomp.exclude]` (gancho só vale na
CPU emulada).

## Luta com o Vile na fase de introdução

O Vile na armadura (objeto do tipo 3 com id 50, em +$0A) começa com 127 de
vida, e a luta é decidida pelo roteiro. Cada tiro do X tira 1, e a luta
acaba bem antes de a vida chegar a zero. O X também não morre: no Normal a
vida dele vai de 3 em 3 (16, 13, 10, 7, 4, 1), e com 1 o Vile paralisa o X e
a cena segue (o Zero chega e a fase termina).

Com a escala de dano isso quebrava (achado em 16/12/2026, relato do Odin):

- Muito fácil (inimigos 3x), atirando no Vile: a vida dele chega a 0 por
  volta do quadro 23500, o jogo trata a armadura como destruída e a cena
  para com o X paralisado e o Vile de pé.
- Difícil (X 2x): 16, 10, 4, 0. O X morre e volta ao checkpoint, e a fase
  não termina. No Pesadelo, o mesmo no primeiro golpe.

Por isso, enquanto houver um objeto com id 50 vivo, os dois ganchos deixam o
dano original (`scripted_fight`). Conferido do estado do
quadro 19900 do trajeto até o Vile, nos cinco níveis, parado e atirando: a
cena vai até o fim e a próxima fase começa. O Normal ficou idêntico (músicas
e registro de objetos iguais byte a byte). O id 50 pode reaparecer na fase 1
da Sigma (o Vile na armadura de novo); lá vale a mesma regra, sem
conferência.

## Conferido

Trajeto intro.pad com `MMX_OBJ_TRACE` (linhas `vidaX` e `vidaI`):

- Normal: X 16, 14, 13, 10, 0; inimigo id 41: 16, 15, 14, 13.
- Muito fácil: X 16 para 15 (o resto acumula); inimigo 16, 13, 10, 7.
- Fácil: inimigo 16, 14, 12.
- Difícil: X 16, 12, 6, 0; inimigo id 41 perde 1 a cada dois tiros.
- Pesadelo: X 16 para 0 no primeiro dano.

## Falta

- Fase 1 da Sigma: ver se o Vile na armadura é o mesmo id 50 e se a luta
  segue.

- Chefes: podem usar outras rotinas de dano (ex.: $82A6F2 subtrai 2). Não
  testado contra um chefe.
- Quedas em espinhos e buracos matam direto em qualquer nível (não passam
  pelo dano).

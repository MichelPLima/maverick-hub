# X1: dificuldade

Estado em 15/12/2026. Opção `mmx1.difficulty` (menu Jogo > Dificuldade),
padrão `normal`. Código em games/mmx1/src/mmx1_diff.c.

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

As rotinas $849E15 e $849F2F estão em `[recomp.exclude]` (gancho só vale na
CPU emulada).

## Conferido

Trajeto intro.pad com `MMX_OBJ_TRACE` (linhas `vidaX` e `vidaI`):

- Normal: X 16, 14, 13, 10, 0; inimigo id 41: 16, 15, 14, 13.
- Muito fácil: X 16 para 15 (o resto acumula); inimigo 16, 13, 10, 7.
- Fácil: inimigo 16, 14, 12.
- Difícil: X 16, 12, 6, 0; inimigo id 41 perde 1 a cada dois tiros.
- Pesadelo: X 16 para 0 no primeiro dano.

## Falta

- Chefes: podem usar outras rotinas de dano (ex.: $82A6F2 subtrai 2). Não
  testado contra um chefe.
- Quedas em espinhos e buracos matam direto em qualquer nível (não passam
  pelo dano).

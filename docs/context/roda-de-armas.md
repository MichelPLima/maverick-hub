# Roda de armas (X1 a X6)

Pedido do usuário em 24/12/2026, como parte do modo Remaster. Troca de arma e
sub-tanque sem abrir a pausa. Opção `mmxN.weapon_wheel` (padrão off; menu
Melhorias > Roda de armas). O desenho está em core/ui/wheel.c. A lógica dos jogos
do SNES, em games/common/mmx_wheel.c, com os endereços de cada um na tabela
`k_wheel` de `mmxN_game.c`; a do X4, do X5 e do X6, em games/common/xps_wheel.c (no fim).

## Uso

| Entrada | O que faz |
| --- | --- |
| analógico direito | abre a roda em volta do X; apontar escolhe, soltar troca |
| teclas 1 a 9 e 0 | arma direta (0 = buster) |
| tecla T | sub-tanque |
| toque | arrastar a partir do botão da roda (acima do X do controle na tela) |

A roda mostra só o que o X tem, com a energia de cada arma. O buster fica no
alto, as armas 1 a 4 descem pela direita, o sub-tanque fica embaixo e as armas
5 a 8 sobem pela esquerda. As extras (Giga Crush, radar do X2, Hyper Charge)
ficam ao lado do sub-tanque. O jogo não para enquanto ela está aberta.

As teclas mapeadas para o jogo (menu Controle > Botões) deixam de ser atalho.

## Como a troca é feita

Um gancho na rotina do próprio jogo que lê o L e o R escreve a arma pedida e
salta para o caminho de "arma já escolhida". Cores, gráficos, som e a carga
desfeita continuam por conta do jogo. Nas situações em que o jogo não deixa
trocar, o pedido espera até 60 quadros e some.

| | X1 | X2 | X3 |
| --- | --- | --- | --- |
| gancho (lê L e R) | $8199EB | $08BF09 | $04AFEF |
| arma escolhida | $819A32 | $08BF56 | $04B045 |
| buster escolhido | $819A14 | $08BF38 | $04B024 |
| arma atual x 2 | $0BDB | $0A0B | $0A0B |
| arma k (energia, bit 6 = tem) | $1F86 + 2k | $1FB9 + 2k | $1FBA + 2k |
| vida / máxima | $0BCF / $1F9A | $09FF / $1FD1 | $09FF / $1FD2 |
| sub-tanques (4 bytes) | $1F83 | $1FB6 | $1FB7 |
| fila de som / posição | $0B72 / $0BA3 | $09A2 / $09D3 | $09A2 / $09D3 |
| som da vida enchendo | $0C | $15 | $15 |

No X3 o pedido passa antes por $04B031, que desfaz a Hyper Charge, e segue em
$04B034. Com o Zero ($0A8E = 2) a roda não abre.

Ela só vale numa fase com a pessoa jogando: na tela de pausa, na demonstração
do título (modo 128 no X1, 0 no X2 e no X3) e sem vida o pedido é ignorado.

## Sub-tanque

Repete a conta da tela de pausa: uma unidade de vida a cada dois quadros, com o
som do jogo. Com o tanque cheio (14), cada unidade dele vale duas de vida. Usa
o tanque com mais energia. Como na pausa, o que sobra quando a vida enche se
perde. O bit 7 da vida pede para redesenhar a barra.

## Ícones

Lidos da ROM do usuário na hora de desenhar: são os do pé da barra de energia.
A lista de envio à VRAM da arma k está em `gfx_table` (índice $3E + 2k) e a
paleta em `pal_table` ($40 + 2k), as duas no banco 6. O buster usa o X do pé da
barra de vida, da VRAM do momento. Nenhum gráfico fica no repositório.

| | X1 | X2 | X3 |
| --- | --- | --- | --- |
| tabela dos gráficos | $98C5 | $9664 | $97AD |
| tabela das paletas | $8133 | $817A | $8180 |
| banco das cores | $05 | $05 | $0C |

## Conferido em 24/12/2026

- Troca para cada arma e sub-tanque nos três jogos, pelo analógico e pelas
  teclas; captura da roda nos três, em 4:3 e em widescreen.
- Pausa e Zero: o pedido é ignorado, e o seguinte, já jogando, vale.
  Demonstração do X1: nada muda. As do X2 e do X3 não apareceram dentro dos
  9300 quadros do teste; seguem a mesma condição.
- Nenhum dos ganchos cai dentro de uma rotina recompilada. O comparador segue
  com 0 divergências nos três jogos.

## X4 (29/12/2026)

- A troca usa a rotina do jogo que lê o L1 e o R1: ela recebe "próxima arma" com só
  a arma pedida disponível, e o resto (cores, som, carga) é por conta dela.
- A roda tem as oito armas, o X-Buster no alto, um tanque de vida embaixo e o tanque
  de armas ao lado. O tanque de vida usado é o primeiro com energia, como na pausa.
- O Zero não troca de arma: com ele a roda só tem os tanques.
- Os ícones saem da VRAM do momento, com as cores da paleta do jogador.
- Nos veículos, na pausa, em cenas e diálogos o pedido é ignorado.

Conferido com o X e o Zero, por analógico, teclas e toque, em 4:3 e em widescreen.

## X5 (30/12/2026)

- A lógica é a do X4 (games/common/xps_wheel.c); os endereços, os ícones e a letra no
  lugar do buster estão em games/mmx5/src/mmx5_wheel.c.
- O X tem as oito armas. O Zero, no disco original, tem as três dele; no Tweaks ele não
  troca de arma, e a roda só tem os tanques.
- **Roda do Tweaks**: o mod tem uma dele no analógico direito. Com a do hub desligada, a
  alavanca chega ao jogo e a dele funciona. Com a do hub ligada, vale só a do hub.

Conferido com o X e o Zero nos dois discos.

## X6 (30/12/2026)

- A lógica é a mesma; o que é do X6 está em games/mmx6/src/mmx6_wheel.c. A procura do
  jogo não dá a volta, então a troca parte sempre do tiro normal.
- O X tem as oito armas. O Zero escolhe cinco: Hyoroga, Rakukojin, Yammar Option,
  Guard Shell e Rekkoha. As outras técnicas dele saem por comando, sem escolher.
- O Giga Attack das armaduras tem botão próprio (R2) e por isso não está na roda.

Conferido com o X e o Zero, no hub.

Testes: `MMX_WHEEL_STICK="quadro-quadro:x:y,..."` empurra o analógico e
`MMX_WHEEL_AT="quadro:vaga,..."` usa o atalho das teclas (100 = sub-tanque).

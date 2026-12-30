# Treino de chefes (X1 a X5)

Pedido do usuário em 24/12/2026: escolher o chefe e a arma e ir direto para a
luta. Código em backends/snes/app/snes_training.c (a máquina de estados) e em
core/app/training_ui.c (as telas); o que muda por jogo está em `k_training`, em
`mmxN_game.c`. O X4 e o X5 usam as mesmas telas e outra máquina: ver o fim.

## Uso

"Treino de chefes", no fim do menu de opções: pelo hub (engrenagem do jogo) ou
no meio de uma partida. Escolhe-se o chefe, a arma e o equipamento:

- `full`: armadura completa, oito corações, todas as armas.
- `none` ("Só o X"): sem armadura nem corações, com as armas.

A luta começa com um relógio no alto da tela. Perdeu: recomeça sozinha.
Venceu: tela com o tempo e o recorde do chefe (`<jogo>.training.best.<n>`).
O menu da luta tem Recomeçar a luta, Outro chefe ou arma e Sair do treino.
Sair volta à partida guardada, no mesmo ponto; quem veio do hub volta ao hub.

Só os oito chefes das fases. As fases finais não entram. Precisa do jogo
interpretado (`--recomp off`, o padrão), como os save states.

## Como chega ao chefe

1. O console reinicia com o progresso do treino, pelo mesmo caminho do
   "Carregar jogo salvo" (docs/context/mmx1-salvamento.md).
2. Na seleção de fases, a fase e o ponto de retorno são escritos na RAM e o
   botão de confirmar é apertado (B no X1, START no X2 e no X3).
3. O X anda para a direita a partir do último ponto de retorno, atravessa a
   porta e a barra do chefe aparece.
4. A vida é enchida e o momento vira um estado.
5. Quando a barra do chefe acaba de encher, o X recebe as armas, a escolhida
   vai para a mão (o caminho da roda de armas) e o relógio começa. As armas não
   podem vir antes: o Magna Centipede (X2) ainda está montando o corpo quando a
   barra aparece, vê a arma dele já ganha e se dá por vencido.

| | X1 | X2 | X3 |
| --- | --- | --- | --- |
| fase | $1F7A | $1FAD | $1FAE |
| ponto de retorno | $1F81 | $1FB4 | $1FB5 |
| antes do chefe, por fase | todos 2 | 4 2 3 2 3 3 3 3 | todos 2 |
| objeto com a barra | $1F0E | $1F1F | $1F1F |

A vida do chefe fica em +$27 do objeto. O avanço rápido não desenha
(`snes_frame_set_skip`): uns 2,9 ms por quadro e uns 5 s por chefe nesta
máquina, só na primeira vez. Depois o estado
`<jogo>-treino-<chefe>-<full|none>.sav`, na pasta de dados, começa a luta na
hora. Ele guarda o hash da ROM: com outra ROM (ou tradução), prepara de novo.

O treino não mexe no progresso: o salvamento automático fica desligado
enquanto dura. F5 e F8 também.

## Conferido em 24/12/2026

- Os 24 chefes com os dois equipamentos: a luta começa, a arma pedida vai para a
  mão e o chefe ataca (capturas uns 1000 quadros depois).
- Vitória nos três jogos (com a vida do chefe forçada), resultado nos três
  idiomas e recorde gravado. Derrota recomeça a luta.
- Rebobinar na luta: até antes do começo, a barra enche de novo; depois de
  morrer, a derrota é desfeita.
- Sair: a partida do X1 e a do X3 seguiram do ponto guardado; pelo hub, volta
  ao hub com o cursor no mesmo jogo.
- Nenhuma luta foi jogada à mão até o fim.

## X4 (29/12/2026)

games/mmx4/src/mmx4_training.c, sobre backends/psx/app/psx_training.c, que serve
também ao X5. Os oito chefes das fases, e uma escolha a mais: o X ou o Zero. O Zero não
escolhe arma: entra com as técnicas.

O caminho é outro. mmx4_start leva o console do liga à fase pelo "Continue" do
próprio jogo (docs/context/mmx4-motor.md, "Do liga até uma fase"), no último ponto
de retorno do trecho do chefe. Dali o personagem anda sozinho até a barra do chefe
aparecer. O estado guardado fica só na memória, o da última luta: trocar de chefe
prepara de novo.

Conferido: as 16 lutas (oito chefes, X e Zero) começam e o chefe ataca; vitória,
derrota, rebobinar na luta, sair para a partida e para o hub. Nenhuma foi jogada à
mão até o fim.

## X5 (30/12/2026)

games/mmx5/src/mmx5_training.c. Os oito chefes das fases, com o X ou o Zero, no disco
original e no Tweaks. As lutas são as salas de revanche do fim do jogo, onde a luta
começa sozinha; os motivos e os endereços estão em docs/context/mmx5-motor.md, "Treino
de chefes".

- `full`: Fourth Armor (só o X), vida máxima, todas as armas e o chefe da revanche.
- `none`: sem armadura nem corações, com as armas, e o chefe no nível 1, como para
  quem o escolhe primeiro.

O estado é guardado quando a barra do chefe começa a encher. O Zero não escolhe arma.

Conferido: os oito chefes no original (X sem itens, Zero completo) e no Tweaks (X
completo com a Tri-Thunder, Zero sem itens) começam e atacam. Vitória, derrota, nova
tentativa e arma escolhida, com o Squid Adler nos dois discos e o Duff McWhalen no
Tweaks. Nenhuma foi jogada à mão até o fim.

Testes: `MMX_TRAINING="quadro:chefe:arma:full|none"` começa nesse quadro
(chefe e arma pelo nome; no X4 e no X5, `:X` ou `:Zero` no fim) e `MMX_TRAINING_SHOT=arquivo` captura a tela de
preparação.

# Modo Original / Remaster, botões e vibração

Pedidos do usuário em 24/12/2026. Valem para os cinco jogos (o X4 entrou em
29/12/2026 e o X5 em 30/12/2026).

## Original / Remaster

A chave no alto do hub (tecla M, X no controle ou toque) liga ou desliga de uma
vez as melhorias recomendadas de todos os jogos. Também está no menu de opções, em
"Modo". Código em core/options/profile.c.

- Original: como no console. É o padrão.
- Remaster: widescreen com os itens da fase, 120 fps, sprites sem limite,
  salvamento automático, roda de armas e os aprimoramentos visuais (brilho dos
  tiros e dos inimigos, aura da carga, rastro do dash, luz no cenário, cenário
  que brilha, profundidade e sombra do X). No X4 e no X5 entra também o
  carregamento rápido.
- Personalizado: aparece quando alguém muda uma dessas opções à mão. Ao trocar
  de modo, as escolhas ficam guardadas em `custom.*`, e a chave passa a ter três
  posições para voltar a elas.

O modo não é gravado: sai dos valores das opções. Ficam de fora, porque são
gosto e não melhoria: filtro, cores, proporção, dificuldade, mods, volume,
controles, rebobinar e vibração. Uma melhoria nova que faça parte do Remaster
entra na lista `k_items`; o último campo diz se ela é de um jogo só.

Um jogo que entra no hub depois de o Remaster já estar escolhido acompanha os
outros (`profile_join`, uma vez, ao abrir): sem isso o modo viraria
"Personalizado" sozinho.

## Botões

Menu Controle > Botões (core/ui/remap.c): os doze botões do SNES e o de
rebobinar, com uma coluna para o teclado e outra para o controle. Escolher uma
linha espera a tecla ou o botão por 6 segundos; Esc cancela. Se ele já está em
outra ação, as duas trocam. "Restaurar os padrões" vale para as duas
colunas.

No X4 e no X5 a tela mostra os nomes e os símbolos do PlayStation e mais duas linhas,
L2 e R2 (`input.kb.L2`, `input.pad.R2`...). As outras são as mesmas opções dos
jogos do SNES, pela posição no controle: B é ✕, A é ○, Y é □ e X é △. O
rebobinar usa o L2 do controle por padrão; quem quiser o L2 do jogo troca um dos
dois.

No X5 a alavanca direita e o R3 chegam ao jogo como num DualShock, enquanto a roda de
armas do hub está desligada: é o que a roda do mod Tweaks usa.

As opções são `input.kb.<BOTÃO>` e `input.pad.<BOTÃO>`, as de antes, mais
`REWIND`. As teclas F1 a F12 são do hub e não podem ser usadas. Uma tecla
mapeada deixa de ser atalho (M, T e números).

## Vibração

`input.rumble` (padrão off; menu Controle > Vibração). games/common/mmx_rumble.c
olha a RAM depois de cada quadro: dano, morte, tiro carregado e explosões. No
Android sem controle externo, vibra o aparelho. Não age na demonstração do
título. No X4 e no X5 é games/common/xps_rumble.c, com os mesmos momentos, o dano no
veículo e os golpes especiais (o Nova Strike no X4, os Giga Attacks no X5).

`MMX_RUMBLE_TRACE=1` escreve cada vibração pedida. Conferido assim nos cinco
jogos; nenhuma foi sentida na mão ainda.

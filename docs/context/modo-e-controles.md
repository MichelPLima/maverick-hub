# Modo Original / Remaster, botões e vibração

Pedidos do usuário em 24/12/2026. Valem para os três jogos.

## Original / Remaster

A chave no alto do hub (tecla M, X no controle ou toque) liga ou desliga de uma
vez as melhorias recomendadas dos três jogos. Também está no menu de opções, em
"Modo". Código em core/options/profile.c.

- Original: como no console. É o padrão.
- Remaster: widescreen com os itens da fase, 120 fps, sprites sem limite,
  salvamento automático, roda de armas e os aprimoramentos visuais (brilho dos
  tiros e dos inimigos, aura da carga, rastro do dash, luz no cenário, cenário
  que brilha, profundidade e sombra do X).
- Personalizado: aparece quando alguém muda uma dessas opções à mão. Ao trocar
  de modo, as escolhas ficam guardadas em `custom.*`, e a chave passa a ter três
  posições para voltar a elas.

O modo não é gravado: sai dos valores das opções. Ficam de fora, porque são
gosto e não melhoria: filtro, cores, proporção, dificuldade, mods, volume,
controles, rebobinar e vibração. Uma melhoria nova que faça parte do Remaster
entra na lista `k_items`.

## Botões

Menu Controle > Botões (core/ui/remap.c): os doze botões do SNES e o de
rebobinar, com uma coluna para o teclado e outra para o controle. Escolher uma
linha espera a tecla ou o botão por 6 segundos; Esc cancela. Se ele já está em
outra ação, as duas trocam. "Restaurar os padrões" vale para as duas
colunas.

As opções são `input.kb.<BOTÃO>` e `input.pad.<BOTÃO>`, as de antes, mais
`REWIND`. As teclas F1 a F12 são do hub e não podem ser usadas. Uma tecla
mapeada deixa de ser atalho (M, T e números).

## Vibração

`input.rumble` (padrão off; menu Controle > Vibração). games/common/mmx_rumble.c
olha a RAM depois de cada quadro: dano, morte, tiro carregado e explosões. No
Android sem controle externo, vibra o aparelho. Não age na demonstração do
título.

`MMX_RUMBLE_TRACE=1` escreve cada vibração pedida. Conferido assim nos três
jogos; nenhuma foi sentida na mão ainda.

# X1: HUD original e endereços da HUD

Achados de 15/12/2026, na ROM USA Rev 1, com despejos de RAM (MMX_RAM_DUMP)
e leitura do código da ROM. Fontes externas conferidas: o mapa de RAM do
Data Crystal (testado na v1.1) e o do TASVideos; onde eles discordam, vale o
que foi visto rodando.

## WRAM (bank $7E)

| Endereço | O que é |
|---|---|
| $0BCF | Vida do X. Durante o teletransporte tem o bit 7 ligado; a HUD usa `& $7F` limitado à vida máxima. |
| $0BDB | Arma atual × 2: 0 buster, 2 Homing Torpedo, 4 Chameleon Sting, 6 Rolling Shield, 8 Fire Wave, 10 Storm Tornado, 12 Electric Spark, 14 Boomerang Cutter, 16 Shotgun Ice (L a partir do buster vai para 16). |
| $1F0E-$1F0F | Endereço (página 0, 16 bits) do objeto do chefe cuja barra está na tela; 0 = nenhum. Gravado pelo próprio chefe (`TDC; STA $1F0E`). A vida fica em +$27 do objeto; o bit 7 é um aviso de "redesenhar a barra" (a rotina só redesenha com ele ligado e o apaga em seguida). |
| $1F10 | Estado da rotina da barra do chefe ($80DA0E). |
| $1F80 | Vidas. |
| $1F83-$1F86 | Sub-tanques: bit 7 = tem, bits 0-3 = carga; cheio = $8E (a ROM compara com #$8E em $82E4FA), ou seja 14 unidades. |
| $1F87-$1F96 | Armas, 2 bytes cada a partir de Homing Torpedo: o primeiro é a fração, o segundo tem a energia nos bits 0-5 (cheio = 28 = $1C) e o bit 6 = arma obtida. O bit 7 do segundo byte cai na primeira vez que a arma é escolhida. |
| $1F7A | Fase atual: 0 introdução, 1 a 8 os chefes na ordem das armas (1 Launch Octopus ... 8 Chill Penguin), 9 em diante a Sigma. |
| $1F99 | Bits 0-3: peças da armadura (capacete $01, braço $02, corpo $04, pernas $08); bits 4-7: sub-tanques pegos. A senha grava o byte inteiro ($80F236). Qual bit é de qual fase: docs/context/mmx1-widescreen.md, "Itens da fase". |
| $1F9A | Vida máxima (16 + 2 por coração). |
| $1F9C | Corações obtidos, um bit por fase. |

O Boomerang Cutter devolve a energia quando o bumerangue volta (visto em
$1F94: 5C, 5B, 5A, 5B, 5C).

## Barras no OAM

As barras são sprites de prioridade 3, sempre nas mesmas entradas (o jogo as
monta no OAM sombra em $7E0700 e manda por DMA no NMI):

| Entradas | Barra | x | atributo | tiles |
|---|---|---|---|---|
| 0-6 | vida do X | 8 | $34 | $80 (cheio), $82/$84 (ponta), $86 (ícone X) |
| 7-15 | arma especial | 24 | $36 | $80-$84 e o ícone da arma ($20 no Shotgun Ice) |
| 16-23 | chefe | 232 ($E8) | $34 | $80-$84 e $AA (ícone de caveira) |

A rotina da barra do chefe começa em $80DA0E (só roda com $1F0E diferente de
zero) e a que a apaga em $80DB13/$80DB2B (y = $E0 nas entradas 16-23).

## HUD alternativa (retirada em 15/12/2026)

Houve uma HUD nova desenhada pelo core (duas versões: painel com barras
horizontais e depois cápsulas verticais com um retrato próprio). O usuário
achou as duas ruins e, sem poder usar o rosto do X (personagem da Capcom),
decidiu retirar a opção. O código saiu do repositório; a história está no
git. Ficaram os endereços acima e a técnica, hoje usada pelo widescreen:

- os ganchos de backends/snes/snes_frame (`snes_frame_set_render_hooks`)
  rodam quando o vblank termina (o NMI já mandou o OAM) e quando o seguinte
  começa. Dá para mexer no OAM da PPU no primeiro e desfazer no segundo: o
  jogo nunca lê o OAM, e a comparação por quadro dá 0 divergências também no
  OAM;
- o teste da barra do chefe sem luta continua valendo para ver a barra
  original:

      MMX_RAM_POKE="3980:E8F:14,3980:1F0E:68,3980:1F0F:0E,3980:1F10:0" \
        mmx1 <rom> --load-state 2300:intro_2300.sav \
        --pad games/mmx1/scripts/pads/intro.pad --window-shot 4050:hud.png

## HUD original no widescreen

Com widescreen, as barras ficariam no meio da tela larga (x = 8 da imagem
original). games/common/mmx_margin.c usa os mesmos ganchos, nos dois jogos,
para levar as entradas das barras às bordas: vida e arma para x - extra (x de
9 bits, com o bit 8 na tabela alta), chefe para x + extra. Só entram as
entradas com o atributo exato da tabela acima, tamanho grande, sem virar, na
coluna da barra e com o bit 8 de x desligado. Até 24/12/2026 bastavam a
prioridade 3 e a tabela 0: sem barra de chefe na tela, uma peça do corpo do X
em x 232 (passando por uma porta) entrava na regra e ia parar na borda. Elas voltam ao valor original (palavra baixa e byte da tabela alta)
no começo do vblank seguinte. A opção é `mmx1.widescreen.hud` (`edge`, o
padrão, ou `center`, onde o jogo põe).

Conferido em 15/12/2026: estados salvos da fase 3 com `edge` e `center`
(quadros 5000 e 7539) são iguais em RAM, VRAM, OAM e registradores; só mudam
14 bytes do `objPriorityBuffer`, rascunho de desenho da PPU que o LakeSnes
não limpa entre linhas e que o jogo não lê.

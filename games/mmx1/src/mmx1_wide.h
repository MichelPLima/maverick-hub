/*
 * Widescreen do X1: ganchos para o jogo preparar o cenário e os inimigos
 * além dos 256 pixels da tela original. Quem desenha as bordas é o fork do
 * PPU (backends/snes/lakesnes); detalhes da ROM em docs/context/mmx1-widescreen.md.
 *
 * Opções:
 *   mmx1.widescreen = on|off        (padrão off)
 *   mmx1.widescreen.extra = n       (pixels a mais de cada lado; padrão: o que
 *                                    a janela pedir, até 96)
 *   mmx1.widescreen.hud = edge|center (padrão edge: as barras da HUD vão
 *                                    para as bordas da tela larga, como na
 *                                    4:3; center deixa onde o jogo põe)
 *   mmx1.widescreen.bars = on|off   (padrão on: tarja preta na margem que fica
 *                                    além dos limites da câmera da sala, a parte
 *                                    que o jogo original nunca mostra)
 */
#ifndef MMX1_WIDE_H
#define MMX1_WIDE_H

#include <stdbool.h>

/* Registra os ganchos (antes de snes_hooks_install). */
void mmx1_wide_init(void);
/* Esquece as faixas carregadas e as filas (o jogo recomeçou). */
void mmx1_wide_reset(void);
/* Depois de carregar um estado ou reiniciar o console: esquece quais grupos de
 * gráficos estão na VRAM até o próximo READY. */
void mmx1_wide_after_load(void);
/* Pixels a mais de cada lado no próximo quadro (0 = desligado). Liga o PPU
 * largo e os ganchos juntos. */
void mmx1_wide_set_extra(int extra);
/* De volta ao hub: tira o PPU largo e os ganchos de desenho. */
void mmx1_wide_leave(void);
void mmx1_wide_set_bars(bool on);
void mmx1_wide_set_hud_edge(bool on);
/* Pixels da margem esquerda e da direita do último quadro que ficam além dos
 * limites da câmera ($1E56/$1E58). 0 sem widescreen ou sem tarja. A tarja é
 * pintada na imagem por snes_frame_mask_wide, sem cobrir a HUD. */
void mmx1_wide_bars(int *left, int *right);

#endif

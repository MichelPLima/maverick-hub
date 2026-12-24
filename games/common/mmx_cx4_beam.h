/*
 * Fachos de luz do X2 e do X3 no widescreen. O Cx4 calcula as duas beiras do
 * facho em cada linha (comando $22, "trapézio") e corta os valores em 0-255
 * para a janela da PPU. Com o facho passando da beira do 4:3, a margem copiava
 * a beira e ficava toda acesa (introdução do X3: um bloco amarelo na janela da
 * esquerda). Um gancho no programa do chip guarda as beiras sem corte, e a
 * margem desenha o facho com a inclinação certa.
 */
#ifndef MMX_CX4_BEAM_H
#define MMX_CX4_BEAM_H

#include <stdint.h>

/* Chamar depois de cx4_hooks_clear. */
void mmx_cx4_beam_init(void);
void mmx_cx4_beam_reset(void);
/* Antes de desenhar cada quadro (MmxMarginGame.before_render). */
void mmx_cx4_beam_before_render(const uint8_t *ram);

#endif

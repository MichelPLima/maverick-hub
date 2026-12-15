/* Fonte pesada do hub, para títulos e selos (ver font_heavy.c). */
#ifndef MMX_CORE_FONT_HEAVY_H
#define MMX_CORE_FONT_HEAVY_H

#include <stdint.h>

#define HEAVY_CELL_W 8      /* glifo mais largo e uma coluna livre */
#define HEAVY_ACCENT_ROWS 3 /* acento e uma linha de folga */
#define HEAVY_BODY_H 8
#define HEAVY_CELL_H 13 /* acentos, corpo e cedilha */
#define HEAVY_SPACE 4   /* avanço do espaço */

int heavy_slot_count(void);
/* Pinta o atlas (um byte por pixel, 0 ou 255) com atlas_w de largura. */
void heavy_build(uint8_t *atlas, int atlas_w);
/* Glifo de um código Unicode em caixa alta; -1 se não houver. */
int heavy_slot(unsigned codepoint);
/* Largura do glifo em pixels da fonte (o avanço é um a mais). */
int heavy_width(int slot);

#endif

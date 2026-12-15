/* Fonte bitmap embutida do hub (ver font.c). */
#ifndef MMX_CORE_FONT_H
#define MMX_CORE_FONT_H

#include <stdbool.h>
#include <stdint.h>

#define FONT_GLYPH_W 5
#define FONT_ACCENT_ROWS 2
#define FONT_CELL_W 6  /* glifo e um pixel de espaço */
#define FONT_CELL_H 11 /* acentos, corpo de 7 e descendente de 2 */
#define FONT_ADVANCE 6
#define FONT_LINE_H 12

/* Número de glifos no atlas. */
int font_slot_count(void);
/* Pinta o atlas (um byte por pixel, 0 ou 255) com atlas_w de largura; a
 * altura necessária é FONT_CELL_H * ceil(slots / (atlas_w / FONT_CELL_W)). */
void font_build(uint8_t *atlas, int atlas_w);
/* Glifo de um código Unicode ('?' se não houver). */
int font_slot(unsigned codepoint);
/* Lê um código UTF-8 e avança o ponteiro. */
unsigned font_next_codepoint(const char **s);

#endif

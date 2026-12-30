/* O relógio do fork do LakeSnes (snes.c nesta pasta). */
#ifndef MMX_SNES_CLOCK_H
#define MMX_SNES_CLOCK_H

#include <stdbool.h>

/* true (padrão): o relógio pula os trechos da linha em que nada acontece.
 * false: o caminho original, um passo de 2 ciclos por vez. O resultado é o
 * mesmo; o original fica de referência para o teste. */
void snes_clock_set_fast(bool on);

#endif

/*
 * Níveis de dificuldade do X4: multiplicam o dano que o jogador toma e o que
 * os inimigos tomam, com os mesmos valores dos jogos do SNES
 * (games/common/mmx_diff.h). Rotinas em docs/context/mmx4-motor.md.
 */
#ifndef MMX4_DIFF_H
#define MMX4_DIFF_H

#include "psx.h"

void mmx4_diff_install(PsxBlockFn *table);
/* Valor da opção mmx4.difficulty; desconhecido vale "normal", o original. */
void mmx4_diff_set(const char *name);

#endif

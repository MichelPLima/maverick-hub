/*
 * Níveis de dificuldade do X5 (games/common/xps_diff.h): os ganchos do dano no
 * jogador e a conta do dano nos inimigos. Valem por cima da dificuldade
 * escolhida no menu do jogo. Rotinas em docs/context/mmx5-motor.md.
 */
#ifndef MMX5_DIFF_H
#define MMX5_DIFF_H

#include "psx.h"

void mmx5_diff_install(PsxBlockFn *table);

#endif

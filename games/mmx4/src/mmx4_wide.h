/*
 * Widescreen do X4: o que o jogo precisa fazer diferente para as margens
 * terem vida. Objetos nascem, continuam ativos e somem contando da beira da
 * tela larga, e não da original. A imagem é de mmx4_view.h.
 */
#ifndef MMX4_WIDE_H
#define MMX4_WIDE_H

#include "psx.h"

void mmx4_wide_install(PsxBlockFn *table);
/* Pixels a mais de cada lado. 0: tudo como no original. */
void mmx4_wide_set(int extra);

#endif

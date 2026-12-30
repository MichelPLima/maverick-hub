/*
 * Widescreen do X4 e do X5: o que o jogo precisa fazer diferente para as
 * margens terem vida. Objetos nascem, continuam ativos e somem contando da
 * beira da tela larga, e não da original. A imagem é de xps_view.h.
 */
#ifndef XPS_WIDE_H
#define XPS_WIDE_H

#include "xps.h"

void xps_wide_install(PsxBlockFn *table, const XpsGame *game);
/* Pixels a mais de cada lado. 0: tudo como no original. */
void xps_wide_set(int extra);
int xps_wide_extra(void);

#endif

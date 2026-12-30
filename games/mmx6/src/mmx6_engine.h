/* O motor do X6 para a parte comum das melhorias (games/common/xps.h). */
#ifndef MMX6_ENGINE_H
#define MMX6_ENGINE_H

#include "xps_view.h"
#include "xps_wide.h"

/* Põe os ganchos da imagem e do widescreen. */
void mmx6_engine_install(PsxBlockFn *table);

#endif

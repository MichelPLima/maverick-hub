/* O motor do X4 para a parte comum das melhorias (games/common/xps.h). */
#ifndef MMX4_ENGINE_H
#define MMX4_ENGINE_H

#include "xps_view.h"
#include "xps_wide.h"

/* Põe os ganchos da imagem e do widescreen. */
void mmx4_engine_install(PsxBlockFn *table);

#endif

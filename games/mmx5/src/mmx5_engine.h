/* O motor do X5 para a parte comum das melhorias (games/common/xps.h). */
#ifndef MMX5_ENGINE_H
#define MMX5_ENGINE_H

#include "xps_view.h"
#include "xps_wide.h"

/* Põe os ganchos da imagem e do widescreen. */
void mmx5_engine_install(PsxBlockFn *table);

#endif

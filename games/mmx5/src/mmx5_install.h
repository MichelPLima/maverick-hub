/* Os ganchos das melhorias do X5, todos de uma vez: o jogo no hub e as
 * ferramentas de teste usam os mesmos. Com tudo desligado eles só passam para
 * a rotina original. */
#ifndef MMX5_INSTALL_H
#define MMX5_INSTALL_H

#include "mmx5_diff.h"
#include "mmx5_engine.h"
#include "mmx5_wheel.h"

static inline void mmx5_install(PsxBlockFn *table) {
  mmx5_engine_install(table);
  mmx5_diff_install(table);
  mmx5_wheel_install(table);
}

#endif

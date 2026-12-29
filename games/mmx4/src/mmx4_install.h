/* Os ganchos das melhorias do X4, todos de uma vez: o jogo no hub e as
 * ferramentas de teste usam os mesmos. Com tudo desligado eles só passam para
 * a rotina original. */
#ifndef MMX4_INSTALL_H
#define MMX4_INSTALL_H

#include "mmx4_diff.h"
#include "mmx4_view.h"
#include "mmx4_wheel.h"
#include "mmx4_wide.h"

static inline void mmx4_install(PsxBlockFn *table) {
  mmx4_view_install(table);
  mmx4_wide_install(table);
  mmx4_diff_install(table);
  mmx4_wheel_install(table);
}

#endif

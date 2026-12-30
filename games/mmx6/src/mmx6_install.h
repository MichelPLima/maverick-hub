/* Os ganchos do X6, todos de uma vez: o jogo no hub e as ferramentas de teste
 * usam os mesmos. Com tudo desligado eles só passam para a rotina original. */
#ifndef MMX6_INSTALL_H
#define MMX6_INSTALL_H

#include "mmx6_engine.h"
#include "mmx6_fix.h"
#include "mmx6_reform.h"
#include "mmx6_wheel.h"

static inline void mmx6_install(PsxBlockFn *table) {
  mmx6_engine_install(table);
  mmx6_fix_install(table);
  mmx6_reform_install(table);
  mmx6_wheel_install(table);
}

#endif

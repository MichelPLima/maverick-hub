/*
 * Modo Reforma: o resgate justo. Um Reploid só pode ser agarrado pelo vírus
 * depois de alguns segundos à vista, e quem vence o Reploid infectado o traz
 * de volta, com o item dele, para resgatar. No original ele morria.
 */
#ifndef MMX6_RESCUE_H
#define MMX6_RESCUE_H

#include "psx.h"

void mmx6_rescue_set_enabled(bool enabled);
void mmx6_rescue_install(PsxBlockFn *table);

#endif

/*
 * Modo Reforma: o que muda numa fase e não cabe nas tabelas de mmx6_stages.c,
 * por ser comportamento. Recycle Lab e Secret Lab 2: a prensa avisa antes de descer. Central
 * Museum: os portais levam primeiro às salas onde falta resgatar alguém.
 */
#ifndef MMX6_RULES_H
#define MMX6_RULES_H

#include "psx.h"

void mmx6_rules_set(uint32_t mask); /* bit 1 << Mmx6Reform */
void mmx6_rules_install(PsxBlockFn *table);

#endif

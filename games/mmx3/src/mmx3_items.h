/*
 * O que falta pegar em cada fase do X3 (coração, sub-tanque ou Ride Armor,
 * peça da armadura ou chip), para os emblemas de games/common/mmx_items. Na
 * seleção de fases vale a fase do cursor; jogando e na tela de pausa, a fase
 * atual. Some na luta com chefe e quando a fase não tem nada faltando.
 * Endereços em docs/context/mmx3-motor.md, "Itens da fase".
 */
#ifndef MMX3_ITEMS_H
#define MMX3_ITEMS_H

#include "mmx_items.h"

int mmx3_items_missing(const uint8_t *ram, MmxItem out[MMX_ITEMS_MAX]);

#endif

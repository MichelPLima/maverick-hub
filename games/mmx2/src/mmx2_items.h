/*
 * O que falta pegar em cada fase do X2 (coração e sub-tanque ou peça da
 * armadura), para os emblemas de games/common/mmx_items. Na seleção de fases
 * vale a fase do cursor; jogando e na tela de pausa, a fase atual. Some na luta
 * com chefe e quando a fase não tem nada faltando. Endereços em
 * docs/context/mmx2-motor.md, "Itens da fase".
 */
#ifndef MMX2_ITEMS_H
#define MMX2_ITEMS_H

#include "mmx_items.h"

int mmx2_items_missing(const uint8_t *ram, MmxItem out[MMX_ITEMS_MAX]);

#endif

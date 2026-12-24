/*
 * O que falta pegar em cada fase do X1 (coração, sub-tanque, peça da
 * armadura), para os emblemas de games/common/mmx_items. Na seleção de fases
 * vale a fase do cursor; jogando e na tela de pausa, a fase atual. Some na luta
 * com chefe (a barra dele fica ali) e quando a fase não tem nada faltando.
 * Endereços e tabela das fases em docs/context/mmx1-widescreen.md, seção
 * "Itens da fase".
 */
#ifndef MMX1_ITEMS_H
#define MMX1_ITEMS_H

#include "mmx_items.h"

int mmx1_items_missing(const uint8_t *ram, MmxItem out[MMX_ITEMS_MAX]);

#endif

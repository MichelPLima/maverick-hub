/*
 * Itens da fase no widescreen: na margem direita da tela larga, na altura da
 * barra de vida, um emblema para cada item da fase que ainda falta pegar.
 *
 * Os emblemas são arte própria no estilo da HUD original (contorno escuro,
 * moldura branca com chanfro cinza, como o emblema do X embaixo da barra de
 * vida), desenhados na imagem larga em pixels do SNES: passam pelos filtros e
 * escurecem nos fades junto com o jogo.
 *
 * O que falta em cada fase vem do jogo (mmx1_items.c, mmx2_items.c, mmx3_items.c). Opção:
 * "<id>.widescreen.items" = on|off (padrão on; só aparece com o widescreen
 * ligado).
 */
#ifndef MMX_ITEMS_H
#define MMX_ITEMS_H

#include <stdbool.h>
#include <stdint.h>

typedef enum MmxItem {
  MMX_ITEM_HEART,
  MMX_ITEM_TANK,
  MMX_ITEM_HELMET, /* peças da armadura */
  MMX_ITEM_ARMS,
  MMX_ITEM_BODY,
  MMX_ITEM_LEGS,
  MMX_ITEM_RIDE,   /* Ride Armor (X3) */
  MMX_ITEM_CHIP,   /* chip da armadura (X3) */
  MMX_ITEM_COUNT
} MmxItem;

#define MMX_ITEMS_MAX 4

/* Escreve em out os itens que faltam na fase da tela, de cima para baixo, e
 * devolve quantos são (0 = não mostrar nada agora). */
typedef int (*MmxItemsMissing)(const uint8_t *ram, MmxItem out[MMX_ITEMS_MAX]);

/* Registra o desenho por cima da imagem larga (snes_frame_set_overlay). */
void mmx_items_init(MmxItemsMissing missing);
void mmx_items_leave(void);
/* O desenho do meio do emblema, 12 x 10 pixels RGBA (0 = transparente), para
 * outras telas. */
#define MMX_ITEM_GLYPH_W 12
#define MMX_ITEM_GLYPH_H 10
void mmx_items_glyph(MmxItem item, uint32_t out[MMX_ITEM_GLYPH_W * MMX_ITEM_GLYPH_H]);
void mmx_items_set_enabled(bool on);

#endif

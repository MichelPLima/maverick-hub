/* Ver mmx4_engine.h. Endereços e rotinas: docs/context/mmx4-motor.md. */
#include "mmx4_engine.h"

#include "mmx4_glow.h"
#include "mmx4_ram.h"

/* Lugar 7: o retrato do chefe. */
static bool hud_piece_right(const Psx *p, uint32_t place) {
  (void)p;
  return place == 7;
}

/* A torre da Bio Laboratory é uma figura da largura da tela original, girando
 * no lugar: o chão que o jogo usa por baixo não aparece. */
static bool screen_only(const Psx *p) {
  return x4_u8(p, X4_STAGE) == 3 && x4_s16(p, X4_LAYERS + 0x20) == 512 && x4_s16(p, X4_LAYERS + 0x22) == 0;
}

static const XpsGame k_engine = {
    .engine = X4_ENGINE,
    .playing = 6,
    .layers = X4_LAYERS,
    .draw_info = X4_DRAW_INFO,
    .tile_cache = X4_TILE_CACHE,
    .tile_cache_width = 32,
    .tile_clut = 0x7900,
    .map_width = X4_LAYOUT_WIDTH,
    .map_height = X4_LAYOUT_HEIGHT,
    .map_size = X4_LAYOUT_SIZE,
    .tile_heads = X4_TILE_HEADS,
    .tile_modes = X4_TILE_MODES,
    .tile_pages = 8,
    .order_size = 12,
    .hud_slot = 3,
    .pool = {[XPS_POOL_OBJ] = {0x801499C8, 0xA000, 0xA000},
             [XPS_POOL_TILE] = {0x8015D9D0, 0x4000, 0x4000},
             [XPS_POOL_HUD] = {0x80139830, 0x200, 0x200},
             [XPS_POOL_GAUGE] = {0x80139E30, 0x78, 0x78}},
    .draw_object = {0x80024334, 0x80024920, 0x80024B9C, 0x8002588C}, /* figura, quadriláteros liso e em degradê, armadura */
    .draw_tiles = 0x80026AA0,
    .draw_blocks = 0x80026CEC,
    .draw_hud_piece = 0x80025188,
    .draw_hud_gauge = 0x80025588,
    .is_far = 0x8002B160,
    .is_off = 0x8002B1E8,
    .update = 0x8002B288,
    .update_margin = 0x8002B318,
    .update_far = 0x8002B3C0,
    .update_quad = 0x800D46F4,
    .effects = X4_EFFECT_OBJECTS,
    .effects_size = X4_EFFECT_COUNT * X4_EFFECT_SIZE,
    .spawn = 0x80028FEC,
    .record_lists = X4_RECORD_LISTS,
    .record_end = 0xFF,
    .hud_piece_right = hud_piece_right,
    .screen_only = screen_only,
    .glow = &g_mmx4_lights,
};

/* Holofotes da fase de introdução: outra lista, com o mesmo tipo de
 * retângulo do surgimento em a0 e a1. */
static PsxBlockFn s_lights;
static void on_lights(Psx *p) {
  p->r[4] -= (uint32_t)xps_wide_extra();
  p->r[5] += (uint32_t)xps_wide_extra();
  x4_original(p, s_lights);
}

void mmx4_engine_install(PsxBlockFn *table) {
  xps_view_install(table, &k_engine);
  xps_wide_install(table, &k_engine);
  x4_hook(table, 0x800B6EB4, on_lights, &s_lights);
}

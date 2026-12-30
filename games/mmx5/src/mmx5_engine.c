/* Ver mmx5_engine.h. Endereços e rotinas: docs/context/mmx5-motor.md. */
#include "mmx5_engine.h"

#include "mmx5_glow.h"
#include "mmx5_ram.h"
#include "psx_scene.h"

static bool hud_piece_right(const Psx *p, uint32_t place) {
  return xps_s16(p, X5_HUD_PLACES + (place & 0xFFu) * 6u) > PSX_SCREEN_W / 2;
}

/* O mod Tweaks desvia o fim do desenho de cada quadrado para uma rotina que
 * olha o bit 0x80 dele. O lugar da rotina pode mudar de uma versão do mod para
 * outra: vale o desvio (j) e, logo adiante, andi $v0, $t1, 0x80. */
static bool front_tiles(const Psx *p) {
  uint32_t op = xps_u32(p, 0x800281A8u);
  if (op >> 26 != 2) return false;
  uint32_t to = (op & 0x3FFFFFFu) << 2;
  for (uint32_t i = 0; i < 16; i++)
    if (xps_u32(p, to + i * 4u) == 0x31220080u) return true;
  return false;
}

/* As cúpulas que giram nas salas de Zero Space 4: quatro telas do mapa, uma a
 * cada dois blocos, e a cúpula que sai por um lado entra pelo outro. */
static XpsBackdrop backdrop(const Psx *p, uint32_t layer, int x, int y) {
  bool dome = layer == 2 && xps_u8(p, X5_STAGE) == 12 && y >> 8 == 9 && x >= 9 * 256 && x < 17 * 256 && (x & 0x1FF) == 0x100;
  return dome ? XPS_BACKDROP_REPEAT : XPS_BACKDROP_NONE;
}

static const XpsGame k_engine = {
    .engine = X5_ENGINE,
    .playing = X5_PLAYING,
    .layers = X5_LAYERS,
    .draw_info = X5_DRAW_INFO,
    .tile_cache = X5_TILE_CACHE,
    .tile_cache_width = 32,
    .tile_clut = 0x7900,
    .map_width = X5_LAYOUT_WIDTH,
    .map_height = X5_LAYOUT_HEIGHT,
    .map_size = X5_LAYOUT_SIZE,
    .tile_heads = X5_TILE_HEADS,
    .tile_modes = X5_TILE_MODES,
    .tile_pages = 17,
    .order_size = 12,
    .hud_slot = 3,
    .tiles_v2 = true,
    .pool = {[XPS_POOL_OBJ] = {0x800AA9A8, 0xA000, 0xA000},
             [XPS_POOL_TILE] = {0x800BE9B0, 0x4000, 0x4000},
             [XPS_POOL_HUD] = {0x800E8588, 0x400, 0x400},
             [XPS_POOL_GAUGE] = {0x800E9188, 0xB4, 0xB4}},
    .draw_object = {0x80024C60, 0x80025240, 0x8002553C, 0x80026CAC}, /* figura, quadriláteros liso e em degradê, armadura */
    .draw_text = {0x80013C04, 0x80016E78, 0x80018AEC, 0x80018ED0, 0x80019130},
    .draw_tiles = 0x80027F88,
    .draw_hud_piece = 0x80026080,
    .draw_hud_gauge = 0x800266D4,
    .is_far = 0x8002D800,
    .is_off = 0x8002D938,
    .update = 0x8002D89C,
    .update_margin = 0x8002D9EC,
    .update_far = 0x8002DAA0,
    .update_quad = 0x80032CEC,
    .effects = X5_EFFECT_OBJECTS,
    .effects_size = X5_EFFECT_COUNT * X5_EFFECT_SIZE,
    .spawn = 0x8002B070,
    .record_lists = X5_RECORD_LISTS,
    .record_end = 0x0F,
    .hud_piece_right = hud_piece_right,
    .backdrop = backdrop,
    .front_tiles = front_tiles,
    .glow = &g_mmx5_lights,
};

void mmx5_engine_install(PsxBlockFn *table) {
  xps_view_install(table, &k_engine);
  xps_wide_install(table, &k_engine);
}

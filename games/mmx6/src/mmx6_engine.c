/* Ver mmx6_engine.h. Endereços e rotinas: docs/context/mmx6-motor.md. */
#include "mmx6_engine.h"

#include "mmx6_ram.h"
#include "psx_scene.h"

static bool hud_piece_right(const Psx *p, uint32_t place) {
  return xps_s16(p, X6_HUD_PLACES + (place & 0xFFu) * 6u) > PSX_SCREEN_W / 2;
}

/* Desenhos do tamanho da tela, um embaixo do outro no mapa, que o jogo troca
 * para animar: a chuva da Inami Temple (na coluna 320 ela está parada) e o
 * túnel da Weapon Center. */
static XpsBackdrop backdrop(const Psx *p, uint32_t layer, int x, int y) {
  if (y & 0xFF) return XPS_BACKDROP_NONE;
  switch (xps_u8(p, X6_STAGE) << 4 | xps_u8(p, X6_AREA)) {
    case 0x060: return layer == 1 && (x == 0 || x == PSX_SCREEN_W) ? XPS_BACKDROP_REPEAT : XPS_BACKDROP_NONE;
    case 0x151: return layer == 1 && x == 0 ? XPS_BACKDROP_REPEAT : XPS_BACKDROP_NONE;
    case 0x080:
    case 0x161: return layer == 2 && x == 0 ? XPS_BACKDROP_MIRROR : XPS_BACKDROP_NONE;
    default: return XPS_BACKDROP_NONE;
  }
}

static const XpsGame k_engine = {
    .engine = X6_ENGINE,
    .playing = X6_PLAYING,
    .layers = X6_LAYERS,
    .draw_info = X6_DRAW_INFO,
    .tile_cache = X6_TILE_CACHE,
    .tile_cache_width = 64,
    .tile_clut = 0x7980,
    .map_width = X6_LAYOUT_WIDTH,
    .map_height = X6_LAYOUT_HEIGHT,
    .map_size = X6_LAYOUT_SIZE,
    .tile_heads = X6_TILE_HEADS,
    .tile_modes = X6_TILE_MODES,
    .tile_pages = 17,
    .order_size = 32,
    .hud_slot = 5,
    .tiles_v2 = true,
    .pool = {[XPS_POOL_OBJ] = {0x800A51B8, 0xA000, 0xA000},
             [XPS_POOL_TILE] = {0x800B91C0, 0x4000, 0x4000},
             [XPS_POOL_HUD] = {0x800E3420, 0x400, 0x400},
             [XPS_POOL_GAUGE] = {0x800E4020, 0xB4, 0xB4}},
    /* figura, figura do Nightmare, quadriláteros em degradê e liso, armadura */
    .draw_object = {0x800232D4, 0x800239CC, 0x80023ED8, 0x800241D4, 0x80025984},
    .draw_text = {0x800144DC, 0x80017630, 0x800199E0},
    .draw_tiles = 0x800270D0,
    .draw_hud_piece = 0x80024CC0,
    .draw_hud_gauge = 0x800253AC,
    .is_far = 0x8002CAB4,
    .is_off = 0x8002CBFC,
    .update = 0x8002CB50,
    .update_margin = 0x8002CCB0,
    .update_far = 0x8002CD6C,
    .update_quad = 0x800328B0,
    .effects = X6_EFFECT_OBJECTS,
    .effects_size = X6_EFFECT_COUNT * X6_EFFECT_SIZE,
    .spawn = 0x80029F38,
    .record_lists = X6_RECORD_LISTS,
    .record_end = 0x0F,
    .hud_piece_right = hud_piece_right,
    .backdrop = backdrop,
    .room_bars = true,
};

void mmx6_engine_install(PsxBlockFn *table) {
  xps_view_install(table, &k_engine);
  xps_wide_install(table, &k_engine);
}

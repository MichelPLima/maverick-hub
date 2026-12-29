/* Ver mmx4_wheel_view.h. */
#include "mmx4_wheel_view.h"

#include "mmx4_ram.h"
#include "mmx4_wheel.h"
#include "mmx_items.h"
#include "ui/i18n.h"
#include "ui/wheel.h"
#include "video/video.h"

#define ICON WHEEL_ICON
#define SLOTS 12

/* O buster no alto, as armas 1 a 4 descendo pela direita, os tanques embaixo
 * e as armas 5 a 8 subindo pela esquerda, como nos jogos do SNES. */
static const int8_t k_slots[SLOTS] = {MMX4_WHEEL_BUSTER, 1, 2, 3, 4, MMX4_WHEEL_WTANK, MMX4_WHEEL_TANK, -1, 5, 6, 7, 8};
static const char *const k_names[9] = {"X-Buster",    "Lightning Web", "Frost Tower",    "Soul Body",   "Rising Fire",
                                       "Ground Hunter", "Aiming Laser", "Double Cyclone", "Twin Slasher"};

static bool s_enabled;
static Wheel s_wheel = {false, -1, 0};
static int s_images[SLOTS]; /* a imagem + 1; 0: ainda não criada */

/* --- ícones ----------------------------------------------------------------------- */

static uint32_t rgb15(uint32_t v) {
  uint32_t r = v & 31, g = v >> 5 & 31, b = v >> 10 & 31;
  return (r << 3 | r >> 2) | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2) << 16 | 0xFF000000u;
}

#define CANVAS 64
/* Desenha uma peça do HUD num quadro de 64 x 64, com a origem dela no meio. É
 * a lista que a rotina 0x80025188 lê: quadrados de 16 x 16 com o número do
 * desenho, a paleta e a posição. colors: endereço das cores (0: as da VRAM). */
static void hud_piece(const Psx *p, uint32_t place, uint32_t piece, uint32_t colors, uint32_t out[CANVAS * CANVAS]) {
  memset(out, 0, CANVAS * CANVAS * sizeof(uint32_t));
  uint32_t archive = x4_u32(p, 0x1F80001Cu), list = archive + x4_u32(p, archive + 4);
  uint32_t count = x4_u16(p, list + piece * 4), at = list + x4_u16(p, list + piece * 4 + 2) * 4u;
  uint32_t clut0 = x4_u16(p, 0x800F30F8u + place * 6);
  if (count > 32) return; /* o HUD não está na memória */
  for (uint32_t i = 0; i < count; i++, at += 4) {
    uint32_t flags = x4_u8(p, at), tile = x4_u8(p, at + 1) | (flags & 3) << 8;
    int dx = (int8_t)x4_u8(p, at + 2) + CANVAS / 2, dy = (int8_t)x4_u8(p, at + 3) + CANVAS / 2;
    uint32_t v = tile / 80 * 256 + tile % 80 + 0x5B0, page = v >> 8, clut = clut0 + (flags >> 2 & 3);
    uint32_t px = (page & 15) * 64 + (v & 15) * 4, py = (page >> 4 & 1) * 256 + (v & 0xF0);
    const uint16_t *shown = &p->vram[(clut >> 6 & 511) * PSX_VRAM_W + (clut & 63) * 16];
    for (int y = 0; y < 16; y++)
      for (int x = 0; x < 16; x++) {
        int ox = dx + x, oy = dy + y;
        if (ox < 0 || oy < 0 || ox >= CANVAS || oy >= CANVAS) continue;
        uint32_t w = p->vram[(py + (uint32_t)y) * PSX_VRAM_W + px + (uint32_t)x / 4];
        uint32_t k = w >> (x & 3) * 4 & 15;
        uint16_t c = colors ? x4_u16(p, colors + k * 2) : shown[k];
        if (c) out[oy * CANVAS + ox] = rgb15(c);
      }
  }
}

/* A parte do desenho que cabe no miolo da vaga (12 x 11), centrada. */
static void put_center(uint32_t out[ICON * ICON], const uint32_t *canvas, int x0, int y0, int x1, int y1) {
  int cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
  for (int y = 2; y <= 12; y++)
    for (int x = 2; x <= 13; x++) {
      int sx = cx + x - 7, sy = cy + y - 7;
      if (sx < x0 || sy < y0 || sx > x1 || sy > y1) continue;
      uint32_t c = canvas[sy * CANVAS + sx];
      if (c) out[y * ICON + x] = c;
    }
}

static void make_icon(const Psx *p, int slot, uint32_t out[ICON * ICON]) {
  static uint32_t canvas[CANVAS * CANVAS];
  if (slot >= MMX4_WHEEL_TANK) {
    uint32_t g[MMX_ITEM_GLYPH_W * MMX_ITEM_GLYPH_H];
    mmx_items_glyph(MMX_ITEM_TANK, g);
    if (slot == MMX4_WHEEL_WTANK) /* o das armas em azul */
      for (int i = 0; i < MMX_ITEM_GLYPH_W * MMX_ITEM_GLYPH_H; i++)
        if (g[i]) g[i] = (g[i] & 0xFF000000u) | ((g[i] >> 1 & 0x7F7F7Fu) + 0x600000u);
    wheel_tank_icon(out, g, MMX_ITEM_GLYPH_W, MMX_ITEM_GLYPH_H);
    return;
  }
  wheel_frame(out);
  if (slot == MMX4_WHEEL_BUSTER) { /* o X no pé da barra de vida */
    hud_piece(p, 0, 0x45, 0, canvas);
    put_center(out, canvas, 17, 58, 30, 63);
    return;
  }
  /* O HUD mostra a arma da vez com as cores que ela dá ao X (menos a Soul
   * Body): as das outras estão no banco de paletas do jogador. */
  uint32_t bank = x4_u32(p, 0x1F800024u) + (((uint32_t)slot - 1) * 64 + 0x40) * 2;
  if (slot == 3) hud_piece(p, 6, 0x51, 0, canvas);
  else hud_piece(p, 5, 0x4Eu + (uint32_t)slot, bank, canvas);
  int x0 = CANVAS, y0 = CANVAS, x1 = -1, y1 = -1;
  for (int y = 0; y < CANVAS; y++)
    for (int x = 0; x < CANVAS; x++)
      if (canvas[y * CANVAS + x]) {
        if (x < x0) x0 = x;
        if (x > x1) x1 = x;
        if (y < y0) y0 = y;
        if (y > y1) y1 = y;
      }
  if (x1 >= 0) put_center(out, canvas, x0, y0, x1, y1);
}

/* Refaz os ícones quando a roda abre: a paleta do HUD muda com a fase. */
static void refresh_images(const Psx *p) {
  uint32_t px[ICON * ICON];
  for (int i = 0; i < SLOTS; i++) {
    if (k_slots[i] < 0) continue;
    make_icon(p, k_slots[i], px);
    if (s_images[i]) video_image_update(s_images[i] - 1, px, ICON, ICON);
    else s_images[i] = video_image_create(px, ICON, ICON) + 1;
  }
}

/* --- roda --------------------------------------------------------------------------- */

static void fill_slots(const Psx *p, WheelSlot out[SLOTS]) {
  int cur = x4_u8(p, X4_PLAYER + 0x93);
  bool zero = x4_u8(p, X4_CHARACTER) != 0;
  memset(out, 0, sizeof(out[0]) * SLOTS);
  for (int i = 0; i < SLOTS; i++) {
    int s = k_slots[i];
    WheelSlot *v = &out[i];
    v->image = s_images[i] - 1;
    v->energy = -1;
    if (s < 0 || (zero && s < MMX4_WHEEL_TANK)) continue;
    v->used = true;
    v->owned = mmx4_wheel_owned(p, s);
    v->current = s == cur;
    v->dim = !mmx4_wheel_useful(p, s);
    if (s != MMX4_WHEEL_BUSTER) v->energy = mmx4_wheel_energy(p, s);
    v->name = s == MMX4_WHEEL_TANK ? tr("Sub-tanque") : s == MMX4_WHEEL_WTANK ? tr("Tanque de armas") : k_names[s];
  }
}

void mmx4_wheel_set_enabled(bool on) {
  s_enabled = on;
  if (!on) wheel_reset(&s_wheel);
}
bool mmx4_wheel_enabled(void) { return s_enabled; }

void mmx4_wheel_select(const Psx *p, int slot) {
  if (s_enabled) mmx4_wheel_request(p, slot);
}

void mmx4_wheel_update(const Psx *p, float x, float y) {
  WheelSlot slots[SLOTS];
  fill_slots(p, slots);
  int chosen = wheel_update(&s_wheel, slots, SLOTS, s_enabled && mmx4_wheel_ready(p), x, y);
  if (chosen >= 0) mmx4_wheel_request(p, k_slots[chosen]);
}

void mmx4_wheel_draw(const Psx *p) {
  static bool shown;
  int iw, ih;
  if (s_wheel.show <= 0 || !video_game_pixels(&iw, &ih)) {
    shown = false;
    return;
  }
  if (!shown) refresh_images(p);
  shown = true;
  WheelSlot slots[SLOTS];
  fill_slots(p, slots);
  int bg = (int8_t)x4_u8(p, X4_PLAYER + 0x14);
  float px = x4_s16(p, X4_PLAYER + 0xA), py = x4_s16(p, X4_PLAYER + 0xE);
  if (bg >= 0 && bg < 3) {
    px -= x4_s16(p, X4_LAYERS + (uint32_t)bg * X4_LAYER_SIZE + 0xA);
    py -= x4_s16(p, X4_LAYERS + (uint32_t)bg * X4_LAYER_SIZE + 0xE);
  }
  wheel_draw(&s_wheel, slots, SLOTS, px + (float)(iw - 320) * 0.5f, py);
}

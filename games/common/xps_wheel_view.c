/* Ver xps_wheel.h. */
#include <string.h>

#include "mmx_items.h"
#include "ui/i18n.h"
#include "ui/wheel.h"
#include "video/video.h"
#include "xps_wheel.h"

#define ICON WHEEL_ICON
#define SLOTS 12

/* O buster no alto, as armas 1 a 4 descendo pela direita, os tanques embaixo
 * e as armas 5 a 8 subindo pela esquerda, como nos jogos do SNES. */
static const int8_t k_slots[SLOTS] = {XPS_WHEEL_BUSTER, 1, 2, 3, 4, XPS_WHEEL_WTANK, XPS_WHEEL_TANK, -1, 5, 6, 7, 8};

static bool s_enabled;
static Wheel s_wheel = {false, -1, 0};
static int s_images[SLOTS]; /* a imagem + 1; 0: ainda não criada */

/* --- ícones ----------------------------------------------------------------------- */

#define CANVAS XPS_WHEEL_CANVAS

static void make_icon(const Psx *p, int slot, uint32_t out[ICON * ICON]) {
  static uint32_t canvas[CANVAS * CANVAS];
  if (slot >= XPS_WHEEL_TANK) {
    uint32_t g[MMX_ITEM_GLYPH_W * MMX_ITEM_GLYPH_H];
    mmx_items_glyph(MMX_ITEM_TANK, g);
    if (slot == XPS_WHEEL_WTANK) /* o das armas em azul */
      for (int i = 0; i < MMX_ITEM_GLYPH_W * MMX_ITEM_GLYPH_H; i++)
        if (g[i]) g[i] = (g[i] & 0xFF000000u) | ((g[i] >> 1 & 0x7F7F7Fu) + 0x600000u);
    wheel_tank_icon(out, g, MMX_ITEM_GLYPH_W, MMX_ITEM_GLYPH_H);
    return;
  }
  wheel_frame(out);
  if (slot == XPS_WHEEL_BUSTER) {
    xps_wheel_game()->buster_icon(p, out);
    return;
  }
  xps_wheel_hud_piece(p, xps_wheel_game()->weapon_icon(p, slot), canvas);
  int x0 = CANVAS, y0 = CANVAS, x1 = -1, y1 = -1;
  for (int y = 0; y < CANVAS; y++)
    for (int x = 0; x < CANVAS; x++)
      if (canvas[y * CANVAS + x]) {
        if (x < x0) x0 = x;
        if (x > x1) x1 = x;
        if (y < y0) y0 = y;
        if (y > y1) y1 = y;
      }
  if (x1 >= 0) xps_wheel_put_center(out, canvas, x0, y0, x1, y1);
}

/* Refaz os ícones quando a roda abre: a paleta do HUD muda com a fase e com o
 * personagem. */
static void refresh_images(const Psx *p) {
  uint32_t px[ICON * ICON];
  for (int i = 0; i < SLOTS; i++) {
    if (k_slots[i] < 0 || !xps_wheel_exists(p, k_slots[i])) continue;
    make_icon(p, k_slots[i], px);
    if (s_images[i]) video_image_update(s_images[i] - 1, px, ICON, ICON);
    else s_images[i] = video_image_create(px, ICON, ICON) + 1;
  }
}

/* --- roda --------------------------------------------------------------------------- */

static void fill_slots(const Psx *p, WheelSlot out[SLOTS]) {
  const XpsWheelGame *g = xps_wheel_game();
  int cur = xps_u8(p, g->player + 0x93);
  memset(out, 0, sizeof(out[0]) * SLOTS);
  for (int i = 0; i < SLOTS; i++) {
    int s = k_slots[i];
    WheelSlot *v = &out[i];
    v->image = s_images[i] - 1;
    v->energy = -1;
    if (s < 0 || !xps_wheel_exists(p, s)) continue;
    v->used = true;
    v->owned = xps_wheel_owned(p, s);
    v->current = s == cur;
    v->dim = !xps_wheel_useful(p, s);
    if (s != XPS_WHEEL_BUSTER) v->energy = xps_wheel_energy(p, s);
    v->name = s == XPS_WHEEL_TANK    ? tr("Sub-tanque")
              : s == XPS_WHEEL_WTANK ? tr("Tanque de armas")
                                     : g->weapon_name(p, s);
  }
}

void xps_wheel_set_enabled(bool on) {
  s_enabled = on;
  if (!on) wheel_reset(&s_wheel);
}
bool xps_wheel_enabled(void) { return s_enabled; }

void xps_wheel_select(const Psx *p, int slot) {
  if (s_enabled) xps_wheel_request(p, slot);
}

void xps_wheel_update(const Psx *p, float x, float y) {
  WheelSlot slots[SLOTS];
  fill_slots(p, slots);
  int chosen = wheel_update(&s_wheel, slots, SLOTS, s_enabled && xps_wheel_ready(p), x, y);
  if (chosen >= 0) xps_wheel_request(p, k_slots[chosen]);
}

void xps_wheel_draw(const Psx *p) {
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
  const uint32_t player = xps_wheel_game()->player;
  int bg = xps_s8(p, player + 0x14);
  float px = xps_s16(p, player + 0xA), py = xps_s16(p, player + 0xE);
  if (bg >= 0 && bg < 3) {
    const uint32_t layer = xps_wheel_game()->layers + (uint32_t)bg * XPS_LAYER_SIZE;
    px -= xps_s16(p, layer + 0xA);
    py -= xps_s16(p, layer + 0xE);
  }
  wheel_draw(&s_wheel, slots, SLOTS, px + (float)(iw - 320) * 0.5f, py);
}

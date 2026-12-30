/* Ver xps_wheel.h. */
#include "xps_wheel.h"

#include <string.h>

#include "ui/wheel.h"

#define PENDING_FRAMES 60 /* quanto um pedido espera o jogo deixar trocar */
#define NONE (-1)
#define TANK_FULL 0x20
#define WEAPONS 9u
#define SOUND_REFILL 0x17u

/* no jogador */
#define HP 0x5Cu
#define HELD 0x7Cu
#define PRESSED 0x80u
#define WEAPON 0x93u
#define BUTTON_NEXT 0x200u
#define BUTTON_PREVIOUS 0x400u

static const XpsWheelGame *G;
static struct {
  int weapon, left;     /* arma pedida e quadros que ela ainda espera */
  int tank;             /* tanque em uso: 0, 1, 2 (o das armas) ou NONE */
  uint32_t last_frame;
} S = {NONE, 0, NONE, 0};

static int hp(const Psx *p) { return xps_u8(p, G->player + HP) & 0x7F; }
static int tank_energy(const Psx *p, int i) { return xps_u8(p, G->tanks + (uint32_t)i) & 0x7F; }
static bool has_tank(const Psx *p, int i) {
  return i < 2 ? xps_u8(p, G->tanks + (uint32_t)i) & 0x80 : (xps_u16(p, G->items) & 0x4000) != 0;
}
/* O jogo gasta o primeiro antes e passa o segundo para o lugar dele. */
static int life_tank(const Psx *p) {
  if (has_tank(p, 0) && tank_energy(p, 0)) return 0;
  if (has_tank(p, 1) && tank_energy(p, 1)) return 1;
  return NONE;
}

static int energy(const Psx *p, uint32_t weapon) {
  uint32_t at = G->energy + weapon * G->energy_size;
  return G->energy_size == 2 ? xps_s16(p, at) : xps_u8(p, at);
}
static void set_energy(Psx *p, uint32_t weapon, int v) {
  uint32_t at = G->energy + weapon * G->energy_size;
  if (G->energy_size == 2) psx_wr16(p, at, (uint32_t)v, 0);
  else psx_wr8(p, at, (uint32_t)v, 0);
}

const XpsWheelGame *xps_wheel_game(void) { return G; }

bool xps_wheel_ready(const Psx *p) { return G->ready(p) && hp(p) > 0; }

bool xps_wheel_exists(const Psx *p, int slot) {
  if (slot == XPS_WHEEL_TANK || slot == XPS_WHEEL_WTANK) return true;
  if (slot >= 1 && slot <= 8) return G->weapon_bit(p, slot) != 0;
  if (slot != XPS_WHEEL_BUSTER) return false;
  for (int i = 1; i <= 8; i++)
    if (G->weapon_bit(p, i)) return true;
  return false; /* não há o que trocar */
}

bool xps_wheel_owned(const Psx *p, int slot) {
  if (slot == XPS_WHEEL_TANK) return has_tank(p, 0) || has_tank(p, 1);
  if (slot == XPS_WHEEL_WTANK) return has_tank(p, 2);
  if (!xps_wheel_exists(p, slot)) return false;
  return slot == XPS_WHEEL_BUSTER || (xps_u8(p, G->owned) & G->weapon_bit(p, slot)) != 0;
}

static bool weapons_full(const Psx *p) {
  for (uint32_t i = 0; i < WEAPONS; i++)
    if (energy(p, i) < G->max_energy(p)) return false;
  return true;
}

bool xps_wheel_useful(const Psx *p, int slot) {
  if (slot == XPS_WHEEL_TANK) return life_tank(p) != NONE && hp(p) < G->max_hp(p);
  if (slot == XPS_WHEEL_WTANK) return tank_energy(p, 2) && !weapons_full(p);
  return slot == XPS_WHEEL_BUSTER || energy(p, (uint32_t)slot) > 0;
}

float xps_wheel_energy(const Psx *p, int slot) {
  if (slot == XPS_WHEEL_TANK) return (float)(tank_energy(p, 0) + tank_energy(p, 1)) / (2 * TANK_FULL);
  if (slot == XPS_WHEEL_WTANK) return (float)tank_energy(p, 2) / TANK_FULL;
  int max = G->max_energy(p);
  return max > 0 ? (float)energy(p, (uint32_t)slot) / (float)max : 0;
}

void xps_wheel_request(const Psx *p, int slot) {
  if (!xps_wheel_ready(p) || !xps_wheel_owned(p, slot)) return;
  if (slot == XPS_WHEEL_TANK || slot == XPS_WHEEL_WTANK) {
    if (S.tank == NONE && xps_wheel_useful(p, slot)) S.tank = slot == XPS_WHEEL_TANK ? life_tank(p) : 2;
    return;
  }
  S.weapon = slot;
  S.left = PENDING_FRAMES;
}

void xps_wheel_reset(void) {
  S.weapon = NONE;
  S.tank = NONE;
}

/* --- troca pelo código do jogo ------------------------------------------------- */

static PsxBlockFn s_select[2], s_tick, s_sound;

static void on_select(Psx *p, int which) {
  const uint32_t who = p->r[4];
  if (S.weapon == NONE || who != G->player) {
    xps_original(p, s_select[which]);
    return;
  }
  const uint32_t owned = xps_u8(p, G->owned), held = xps_u16(p, who + HELD), pressed = xps_u16(p, who + PRESSED);
  const uint32_t bit = S.weapon ? G->weapon_bit(p, S.weapon) : 0;
  const uint8_t current = xps_u8(p, who + WEAPON);
  if (current == S.weapon || --S.left < 0 || (S.weapon && !bit)) {
    S.weapon = NONE;
    xps_original(p, s_select[which]);
    return;
  }
  const bool rewind = G->from_buster && S.weapon != XPS_WHEEL_BUSTER;
  psx_wr8(p, G->owned, bit, 0);
  psx_wr16(p, who + HELD, held & ~(BUTTON_NEXT | BUTTON_PREVIOUS), 0);
  psx_wr16(p, who + PRESSED, BUTTON_NEXT, 0);
  if (rewind) psx_wr8(p, who + WEAPON, XPS_WHEEL_BUSTER, 0);
  xps_call(p, G->fn_select[which], s_select[which], p->r[31]);
  if (rewind && xps_u8(p, who + WEAPON) == XPS_WHEEL_BUSTER) psx_wr8(p, who + WEAPON, current, 0); /* não deixou */
  psx_wr8(p, G->owned, owned, 0);
  psx_wr16(p, who + HELD, held, 0);
  psx_wr16(p, who + PRESSED, pressed, 0);
}
static void on_select_0(Psx *p) { on_select(p, 0); }
static void on_select_1(Psx *p) { on_select(p, 1); }

/* --- ícones ----------------------------------------------------------------------- */

static uint32_t rgb15(uint32_t v) {
  uint32_t r = v & 31, g = v >> 5 & 31, b = v >> 10 & 31;
  return (r << 3 | r >> 2) | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2) << 16 | 0xFF000000u;
}

#define CANVAS XPS_WHEEL_CANVAS
/* É a lista que a rotina draw_hud_piece do jogo lê: quadrados de 16 x 16 com o
 * número do desenho, a paleta e a posição. */
void xps_wheel_hud_piece(const Psx *p, XpsWheelIcon icon, uint32_t out[CANVAS * CANVAS]) {
  memset(out, 0, CANVAS * CANVAS * sizeof(uint32_t));
  uint32_t archive = xps_u32(p, icon.weapon_sheet ? 0x1F80003Cu : 0x1F80001Cu);
  uint32_t list = archive + xps_u32(p, archive + (icon.weapon_sheet ? 0 : 4));
  uint32_t count = xps_u16(p, list + icon.piece * 4), at = list + xps_u16(p, list + icon.piece * 4 + 2) * 4u;
  uint32_t clut0 = xps_u16(p, G->hud_places + icon.place * 6 + 4);
  if (count > 32) return; /* o HUD não está na memória */
  for (uint32_t i = 0; i < count; i++, at += 4) {
    uint32_t flags = xps_u8(p, at), tile = xps_u8(p, at + 1) | (flags & 3) << 8;
    int dx = (int8_t)xps_u8(p, at + 2) + CANVAS / 2, dy = (int8_t)xps_u8(p, at + 3) + CANVAS / 2;
    uint32_t v = icon.weapon_sheet ? tile + 0x1E00 : tile / 80 * 256 + tile % 80 + 0x5B0, page = v >> 8, clut = clut0 + (flags >> 2 & 3);
    uint32_t px = (page & 15) * 64 + (v & 15) * 4, py = (page >> 4 & 1) * 256 + (v & 0xF0);
    const uint16_t *shown = &p->vram[(clut >> 6 & 511) * PSX_VRAM_W + (clut & 63) * 16];
    for (int y = 0; y < 16; y++)
      for (int x = 0; x < 16; x++) {
        int ox = dx + x, oy = dy + y;
        if (ox < 0 || oy < 0 || ox >= CANVAS || oy >= CANVAS) continue;
        uint32_t w = p->vram[(py + (uint32_t)y) * PSX_VRAM_W + px + (uint32_t)x / 4];
        uint32_t k = w >> (x & 3) * 4 & 15;
        uint16_t c = icon.colors ? xps_u16(p, icon.colors + k * 2) : shown[k];
        if (c) out[oy * CANVAS + ox] = rgb15(c);
      }
  }
}

/* A parte do desenho que cabe no miolo da vaga (12 x 11), centrada. */
void xps_wheel_put_center(uint32_t *out, const uint32_t *canvas, int x0, int y0, int x1, int y1) {
  int cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
  for (int y = 2; y <= 12; y++)
    for (int x = 2; x <= 13; x++) {
      int sx = cx + x - 7, sy = cy + y - 7;
      if (sx < x0 || sy < y0 || sx > x1 || sy > y1) continue;
      uint32_t c = canvas[sy * CANVAS + sx];
      if (c) out[y * WHEEL_ICON + x] = c;
    }
}

/* Um X ou um Z com as cores dos ícones desse lugar do HUD (azuis com o X,
 * vermelhas com o Zero). */
void xps_wheel_letter(const Psx *p, uint32_t place, bool zero, uint32_t *icon) {
  static const char *const k_letters[2][10] = {
      {"###......###", ".###....###.", "..###..###..", "...######...", "....####....", "....####....", "...######...",
       "..###..###..", ".###....###.", "###......###"},
      {"############", "############", ".......####.", "......####..", ".....####...", "...####.....", "..####......",
       ".####.......", "############", "############"}};
  const char *const *letter = k_letters[zero];
  uint32_t clut = xps_u16(p, G->hud_places + place * 6 + 4);
  const uint16_t *colors = &p->vram[(clut >> 6 & 511) * PSX_VRAM_W + (clut & 63) * 16];
  for (int y = 0; y < 10; y++)
    for (int x = 0; x < 12; x++)
      if (letter[y][x] == '#') {
        uint32_t c = colors[1 + y / 4], r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31;
        icon[(y + 2) * WHEEL_ICON + x + 2] = r << 3 | g << 11 | b << 19 | 0xFF000000u;
      }
}

/* --- tanques ----------------------------------------------------------------------- */

/* Como na pausa: uma unidade a cada dois quadros, até o tanque acabar. */
static bool tank_step(Psx *p) {
  int left = tank_energy(p, S.tank);
  if (!left || !hp(p)) {
    if (S.tank == 0 && has_tank(p, 1)) { /* o segundo passa para o lugar do primeiro */
      psx_wr8(p, G->tanks, xps_u8(p, G->tanks + 1), 0);
      psx_wr8(p, G->tanks + 1, 0x80, 0);
    }
    S.tank = NONE;
    return false;
  }
  if (S.tank == 2) {
    if (weapons_full(p)) { /* o que sobra fica, como na pausa */
      S.tank = NONE;
      return false;
    }
    int max = G->max_energy(p);
    for (uint32_t i = 0; i < WEAPONS; i++) {
      int v = energy(p, i) + G->tank_gain;
      if (energy(p, i) < max) set_energy(p, i, v < max ? v : max);
    }
    psx_wr8(p, G->tanks + 2, (uint32_t)left - 1u, 0);
    return true;
  }
  int max = G->max_hp(p);
  psx_wr8(p, G->tanks + (uint32_t)S.tank, (uint32_t)(left - 1) | 0x80u, 0);
  psx_wr8(p, G->player + HP, (uint32_t)(hp(p) < max ? hp(p) + 1 : max) | (xps_u8(p, G->player + HP) & 0x80u), 0);
  return true;
}

static void on_tick(Psx *p) {
  uint32_t frame = xps_u32(p, G->frame_counter);
  if (S.tank != NONE && frame != S.last_frame && !(frame & 1) && tank_step(p) && !(frame & 3)) {
    const uint32_t a[4] = {p->r[4], p->r[5], p->r[6], p->r[7]}, ra = p->r[31];
    p->r[4] = 0;
    p->r[5] = SOUND_REFILL;
    p->r[6] = 0;
    xps_call(p, G->fn_sound, s_sound, ra);
    for (int i = 0; i < 4; i++) p->r[4 + i] = a[i];
    p->pc = G->fn_tick;
  }
  S.last_frame = frame;
  xps_original(p, s_tick);
}

void xps_wheel_install(PsxBlockFn *table, const XpsWheelGame *game) {
  G = game;
  xps_hook(table, G->fn_select[0], on_select_0, &s_select[0]);
  if (G->fn_select[1]) xps_hook(table, G->fn_select[1], on_select_1, &s_select[1]);
  xps_hook(table, G->fn_tick, on_tick, &s_tick);
  s_sound = table[(G->fn_sound & 0x1FFFFFu) >> 2];
}

/* Ver mmx5_wheel.h. */
#include "mmx5_wheel.h"

#include "mmx5_ram.h"
#include "ui/wheel.h"
#include "xps_wheel.h"

#define ZERO_SELECT 0x8003DB8Cu
#define HUD_ICONS 0x8007182Cu /* peça do HUD de cada arma: oito do X e três do Zero */
#define ICON_PLACE 5u

static bool ready(const Psx *p) {
  return xps_u8(p, X5_ENGINE) == X5_PLAYING && xps_u8(p, X5_ENGINE + 1) == 0 && !xps_u8(p, X5_ENGINE + 0x1C) &&
         xps_u8(p, X5_ENGINE + 0x1F) && !xps_u8(p, X5_PLAYER + 0xD3);
}
static int max_hp(const Psx *p) { return xps_u8(p, X5_ENGINE + 0x47 + (xps_u8(p, X5_PLAYER + 2) != 0)); }
static int max_energy(const Psx *p) { return xps_u16(p, X5_PLAYER + 0x148); }

static uint32_t weapon_bit(const Psx *p, int weapon) {
  static const uint8_t k_zero[3] = {0x02, 0x20, 0x40};
  if (!xps_u8(p, X5_PLAYER + 2)) return 1u << (weapon - 1);
  /* andi a0, a2, 0x600: o mod tira daqui a leitura dos botões. */
  if (weapon > 3 || xps_u32(p, ZERO_SELECT + 0x64) != 0x30C40600u) return 0;
  return k_zero[weapon - 1];
}

static const char *weapon_name(const Psx *p, int weapon) {
  static const char *const k_x[9] = {"X-Buster",    "Crescent Shot", "Dark Hold",  "Goo Shaver", "Ground Fire",
                                     "Tri-Thunder", "F-Laser",       "Spike Ball", "Wing Spiral"};
  static const char *const k_zero[4] = {"Z-Saber", "Dark Hold", "C-Flasher", "Twin Dream"};
  return xps_u8(p, X5_PLAYER + 2) ? k_zero[weapon & 3] : k_x[weapon];
}

static XpsWheelIcon weapon_icon(const Psx *p, int weapon) {
  uint32_t row = xps_u8(p, X5_PLAYER + 2) ? 8 : 0;
  return (XpsWheelIcon){xps_u8(p, HUD_ICONS + row + (uint32_t)weapon - 1), ICON_PLACE, 0};
}

/* O emblema do HUD muda de lugar com o mod: a letra é nossa, com as cores dos
 * ícones (azuis com o X, vermelhas com o Zero). */
static void buster_icon(const Psx *p, uint32_t *icon) {
  static const char *const k_letters[2][10] = {
      {"###......###", ".###....###.", "..###..###..", "...######...", "....####....", "....####....", "...######...",
       "..###..###..", ".###....###.", "###......###"},
      {"############", "############", ".......####.", "......####..", ".....####...", "...####.....", "..####......",
       ".####.......", "############", "############"}};
  const char *const *letter = k_letters[xps_u8(p, X5_PLAYER + 2) != 0];
  uint32_t clut = xps_u16(p, X5_HUD_PLACES + ICON_PLACE * 6 + 4);
  const uint16_t *colors = &p->vram[(clut >> 6 & 511) * PSX_VRAM_W + (clut & 63) * 16];
  for (int y = 0; y < 10; y++)
    for (int x = 0; x < 12; x++)
      if (letter[y][x] == '#') {
        uint32_t c = colors[1 + y / 4], r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31;
        icon[(y + 2) * WHEEL_ICON + x + 2] = r << 3 | g << 11 | b << 19 | 0xFF000000u;
      }
}

static const XpsWheelGame k_game = {
    .player = X5_PLAYER,
    .owned = X5_PLAYER + 0xC9u,
    .energy = X5_PLAYER + 0xA8u,
    .energy_size = 2,
    .tanks = X5_ENGINE + 0x76u,
    .items = X5_ENGINE + 0x7Eu,
    .frame_counter = X5_FRAME_COUNTER,
    .layers = X5_LAYERS,
    .hud_places = X5_HUD_PLACES,
    .tank_gain = 6,
    .from_buster = true,
    .fn_select = {0x8003DD3Cu, ZERO_SELECT},
    .fn_tick = 0x80022084u, /* tiros do jogador */
    .fn_sound = 0x80016490u,
    .ready = ready,
    .max_hp = max_hp,
    .max_energy = max_energy,
    .weapon_bit = weapon_bit,
    .weapon_name = weapon_name,
    .weapon_icon = weapon_icon,
    .buster_icon = buster_icon,
};

void mmx5_wheel_install(PsxBlockFn *table) { xps_wheel_install(table, &k_game); }

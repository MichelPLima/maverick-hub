/* Ver mmx6_wheel.h. */
#include "mmx6_wheel.h"

#include "mmx6_ram.h"
#include "xps_wheel.h"

#define HUD_ICONS 0x80071DBCu /* peça do HUD de cada arma: oito do X e cinco do Zero */
#define ICON_PLACE 5u
#define GAUGE_PLACE 0u /* a barra de vida, com as cores de cada personagem */

static bool ready(const Psx *p) {
  return xps_u8(p, X6_ENGINE) == X6_PLAYING && xps_u8(p, X6_ENGINE + 1) == 0 && !xps_u8(p, X6_ENGINE + 0x1C) &&
         xps_u8(p, X6_ENGINE + 0x1F) && !xps_u8(p, X6_PLAYER + 0xD3);
}
static int max_hp(const Psx *p) { return xps_u8(p, X6_ENGINE + X6_GAME_MAX_HP + (xps_u8(p, X6_PLAYER + 2) != 0)); }
static int max_energy(const Psx *p) { return xps_u16(p, X6_PLAYER + 0x14Au); }

/* O Zero só escolhe as técnicas do botão especial, numa ordem própria. */
static uint32_t weapon_bit(const Psx *p, int weapon) {
  static const uint8_t k_zero[5] = {0x02, 0x08, 0x01, 0x40, 0x80};
  if (!xps_u8(p, X6_PLAYER + 2)) return 1u << (weapon - 1);
  return weapon <= 5 ? k_zero[weapon - 1] : 0;
}

static const char *weapon_name(const Psx *p, int weapon) {
  static const char *const k_x[9] = {"X-Buster",    "Yammar Option", "Ice Burst",  "Magma Blade", "Metal Anchor",
                                     "Ground Dash", "Meteor Rain",   "Guard Shell", "Ray Arrow"};
  static const char *const k_zero[6] = {"Z-Saber", "Hyoroga", "Rakukojin", "Yammar Option", "Guard Shell", "Rekkoha"};
  return xps_u8(p, X6_PLAYER + 2) ? k_zero[weapon <= 5 ? weapon : 0] : k_x[weapon];
}

static XpsWheelIcon weapon_icon(const Psx *p, int weapon) {
  uint32_t row = xps_u8(p, X6_PLAYER + 2) ? 8 : 0;
  return (XpsWheelIcon){xps_u8(p, HUD_ICONS + row + (uint32_t)weapon - 1), ICON_PLACE, 0, true};
}

static void buster_icon(const Psx *p, uint32_t *icon) {
  xps_wheel_letter(p, GAUGE_PLACE, xps_u8(p, X6_PLAYER + 2) != 0, icon);
}

static const XpsWheelGame k_game = {
    .player = X6_PLAYER,
    .owned = X6_PLAYER + 0xC9u,
    .energy = X6_PLAYER + 0xA8u,
    .energy_size = 2,
    .tanks = X6_ENGINE + X6_GAME_TANKS,
    .items = X6_ENGINE + X6_GAME_ITEMS,
    .frame_counter = X6_FRAME_COUNTER,
    .layers = X6_LAYERS,
    .hud_places = X6_HUD_PLACES,
    .tank_gain = 6,
    .from_buster = true,
    .fn_select = {0x8003DD6Cu, 0x8003DBDCu},
    .fn_tick = 0x8002012Cu, /* tiros do jogador */
    .fn_sound = 0x80016C48u,
    .ready = ready,
    .max_hp = max_hp,
    .max_energy = max_energy,
    .weapon_bit = weapon_bit,
    .weapon_name = weapon_name,
    .weapon_icon = weapon_icon,
    .buster_icon = buster_icon,
};

void mmx6_wheel_install(PsxBlockFn *table) { xps_wheel_install(table, &k_game); }

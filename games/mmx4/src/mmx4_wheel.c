/* Ver mmx4_wheel.h. */
#include "mmx4_wheel.h"

#include "mmx4_ram.h"
#include "xps_wheel.h"

static bool ready(const Psx *p) {
  return x4_u8(p, X4_ENGINE) == 6 && x4_u8(p, X4_ENGINE + 1) == 0 && !x4_u8(p, X4_ENGINE + 0x1C) &&
         x4_u8(p, X4_ENGINE + 0x1F) && !x4_u8(p, X4_PLAYER + 0xC3);
}
static int max_hp(const Psx *p) { return x4_u8(p, X4_ENGINE + 0x46); }
static int max_energy(const Psx *p) {
  (void)p;
  return 0x30;
}
/* O Zero luta sempre com o sabre. */
static uint32_t weapon_bit(const Psx *p, int weapon) { return x4_u8(p, X4_CHARACTER) ? 0 : 1u << (weapon - 1); }

static const char *weapon_name(const Psx *p, int weapon) {
  static const char *const k_names[9] = {"X-Buster",    "Lightning Web", "Frost Tower",    "Soul Body",   "Rising Fire",
                                         "Ground Hunter", "Aiming Laser", "Double Cyclone", "Twin Slasher"};
  (void)p;
  return k_names[weapon];
}

/* O HUD mostra a arma da vez com as cores que ela dá ao X (menos a Soul
 * Body): as das outras estão no banco de paletas do jogador. */
static XpsWheelIcon weapon_icon(const Psx *p, int weapon) {
  if (weapon == 3) return (XpsWheelIcon){0x51, 6, 0, false};
  return (XpsWheelIcon){0x4Eu + (uint32_t)weapon, 5, x4_u32(p, 0x1F800024u) + (uint32_t)weapon * 0x80, false};
}

static void buster_icon(const Psx *p, uint32_t *icon) { /* o X no pé da barra de vida */
  static uint32_t canvas[XPS_WHEEL_CANVAS * XPS_WHEEL_CANVAS];
  xps_wheel_hud_piece(p, (XpsWheelIcon){0x45, 0, 0, false}, canvas);
  xps_wheel_put_center(icon, canvas, 17, 58, 30, 63);
}

static const XpsWheelGame k_game = {
    .player = X4_PLAYER,
    .owned = X4_PLAYER + 0xB9u,
    .energy = X4_PLAYER + 0xA8u,
    .energy_size = 1,
    .tanks = X4_ENGINE + 0x5Cu,
    .items = X4_ENGINE + 0x5Au,
    .frame_counter = X4_FRAME_COUNTER,
    .layers = X4_LAYERS,
    .hud_places = 0x800F30F4u,
    .tank_gain = 1,
    .fn_select = {0x80036F50u, 0},
    .fn_tick = 0x80021340u, /* tiros do jogador */
    .fn_sound = 0x8001540Cu,
    .ready = ready,
    .max_hp = max_hp,
    .max_energy = max_energy,
    .weapon_bit = weapon_bit,
    .weapon_name = weapon_name,
    .weapon_icon = weapon_icon,
    .buster_icon = buster_icon,
};

void mmx4_wheel_install(PsxBlockFn *table) { xps_wheel_install(table, &k_game); }

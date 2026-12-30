/* Ver mmx4_rumble.h. */
#include "mmx4_rumble.h"

#include "mmx4_ram.h"

static int ride_hp(const Psx *p) {
  return x4_u8(p, X4_PLAYER + 0xC5) & 0x80 ? x4_u8(p, X4_RIDE + 0x5C) & 0x7F : -1;
}

/* Tiros do X: 9 meio carregado; 10 a 17 armas carregadas; 18 normal, 19 da
 * reserva e 20 de plasma; 22 Nova Strike. */
static XpsRumbleShot shot(int type) {
  if (type == 9) return XPS_SHOT_HALF;
  if (type >= 10 && type <= 17) return XPS_SHOT_WEAPON;
  if (type >= 18 && type <= 20) return XPS_SHOT_FULL;
  return type == 22 ? XPS_SHOT_GIGA : XPS_SHOT_PLAIN;
}

const XpsRumbleGame g_mmx4_rumble = {
    .engine = X4_ENGINE,
    .playing = 6,
    .player = X4_PLAYER,
    .ride_hp = ride_hp,
    .weapons = X4_WEAPON_OBJECTS,
    .weapon_count = X4_WEAPON_COUNT,
    .weapon_size = X4_WEAPON_SIZE,
    .visuals = X4_VISUAL_OBJECTS,
    .visual_count = X4_VISUAL_COUNT,
    .visual_size = X4_VISUAL_SIZE,
    .blast = 4,
    .shot = shot,
};

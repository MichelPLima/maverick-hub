/* Ver mmx5_rumble.h. */
#include "mmx5_rumble.h"

#include "mmx5_ram.h"

static int ride_hp(const Psx *p) {
  int ride = xps_s8(p, X5_PLAYER + X5_PLAYER_RIDE);
  if (ride >= 0) return -1;
  return xps_u8(p, (ride == X5_RIDE_BIKE ? X5_BIKE : X5_ARMOR) + 0x5C) & 0x7F;
}

/* Tiros do X: 9 meio carregado; 10 a 17 armas carregadas; 18 sem armadura, 19
 * da Falcon, 20 de plasma e 46 da Gaea. */
static XpsRumbleShot shot(int type) {
  if (type == 9) return XPS_SHOT_HALF;
  if (type >= 10 && type <= 17) return XPS_SHOT_WEAPON;
  return (type >= 18 && type <= 20) || type == 46 ? XPS_SHOT_FULL : XPS_SHOT_PLAIN;
}

/* Ação do jogador: Nova Strike, a da Falcon, a da Gaea e a do Zero. */
static bool giga(const Psx *p) {
  uint8_t action = xps_u8(p, X5_PLAYER + 5);
  return action == 0x22 || action == 0x24 || action == 0x25 || action == 0x3A;
}

const XpsRumbleGame g_mmx5_rumble = {
    .engine = X5_ENGINE,
    .playing = X5_PLAYING,
    .player = X5_PLAYER,
    .ride_hp = ride_hp,
    .weapons = X5_WEAPON_OBJECTS,
    .weapon_count = X5_WEAPON_COUNT,
    .weapon_size = X5_WEAPON_SIZE,
    .visuals = X5_VISUAL_OBJECTS,
    .visual_count = X5_VISUAL_COUNT,
    .visual_size = X5_VISUAL_SIZE,
    .blast = 4,
    .shot = shot,
    .giga = giga,
};

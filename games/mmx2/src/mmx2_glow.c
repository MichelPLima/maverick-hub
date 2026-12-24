/* Objetos do X2 para os aprimoramentos visuais: ver mmx2_glow.h. */
#include "mmx2_glow.h"

#include <stdlib.h>

#include "mmx2_scenery.h"
#include "mmx_cx4_sprites.h"
#include "mmx_sprites.h"

#define PLAYER_OBJ 0x09D8   /* o X */
#define PLAYER_STATE 0x02   /* 4 andando, 6 subindo, 8 caindo, $14 dash */
#define PLAYER_SPEED 0x1A   /* velocidade x, 16 bits com sinal: $178 andando, $375 no dash */
#define STATE_DASH 0x14
#define DASH_SPEED 0x300
#define CHARGE_OBJ 0x0B48   /* faíscas da carga do buster (só durante a carga) */
#define SHOT_FIRST 0x10D8   /* tiros do X: 9 x $40 */
#define SHOT_END 0x1318
#define ESHOT_FIRST 0x1318  /* tiros dos inimigos: 8 x $40 */
#define ESHOT_END 0x1518
#define ITEM_FIRST 0x1518   /* itens e outros (fila 0): 16 x $30 */
#define ITEM_END 0x1818
#define FX_FIRST 0x1818     /* efeitos: 40 x $20 */
#define FX_END 0x1D18

static uint16_t ram16(const uint8_t *ram, int a) { return (uint16_t)(ram[a] | ram[a + 1] << 8); }

/* Tipos (+$0A) vistos nas oito fases e nas dos X-Hunters (docs/context/
 * mmx2-motor.md, "Objetos"). Tiros dos inimigos: brilham todos menos os
 * objetos físicos desta lista. */
static bool solid_shot(uint8_t t) {
  switch (t) {
    case 0x03: /* capacete do robô */
    case 0x06: /* sucata */
    case 0x08: /* semente da Wire Sponge */
    case 0x09: /* filhote do Bubble Crab na bolha */
    case 0x0A: /* pedaço de inimigo */
    case 0x0B: /* cristal da Crystal Snail */
    case 0x10: /* fio da Wire Sponge */
    case 0x14: /* estrela da Magna Centipede */
    case 0x16: /* peça que prende o X, da Magna Centipede */
    case 0x1D: /* osso */
    case 0x1E: /* mina */
    case 0x1F: /* roda do Wheel Gator */
    case 0x20: /* míssil */
      return true;
  }
  return false;
}

static int category(uint16_t obj, const uint8_t *ram) {
  if (obj == PLAYER_OBJ) return MMX_GLOW_PLAYER;
  if (obj == CHARGE_OBJ) return MMX_GLOW_CHARGE;
  if (obj >= SHOT_FIRST && obj < SHOT_END) return MMX_GLOW_XSHOT;
  uint8_t t = ram[obj + MMX_OBJ_TYPE];
  if (obj >= ESHOT_FIRST && obj < ESHOT_END) return solid_shot(t) ? MMX_GLOW_NONE : MMX_GLOW_ESHOT;
  /* Energia de arma, vida, sub-tanque e coração. */
  if (obj >= ITEM_FIRST && obj < ITEM_END)
    return t == 0x01 || t == 0x02 || t == 0x05 || t == 0x0B ? MMX_GLOW_ITEM : MMX_GLOW_NONE;
  /* Faísca, explosão, estouro, fogo no chão (Flame Stag) e orbe de luz
   * (Crystal Snail). */
  if (obj >= FX_FIRST && obj < FX_END)
    return t == 0x01 || t == 0x02 || t == 0x0B || t == 0x26 || t == 0x3A ? MMX_GLOW_FX : MMX_GLOW_NONE;
  return MMX_GLOW_NONE;
}

static bool dashing(const uint8_t *ram) {
  int16_t speed = (int16_t)ram16(ram, PLAYER_OBJ + PLAYER_SPEED);
  return ram[PLAYER_OBJ + PLAYER_STATE] == STATE_DASH || abs(speed) >= DASH_SPEED;
}

const MmxGlowGame g_mmx2_glow = {
    .playing = mmx_cx4_playing,
    .category = category,
    .dashing = dashing,
    .scenery = mmx2_scenery_tables,
    .player = PLAYER_OBJ,
    .charge = CHARGE_OBJ,
    .shot_first = SHOT_FIRST,
    .shot_end = SHOT_END,
    .cam_x = 0x1E5D,
    .cam_y = 0x1E60,
    .stage = 0x1FAD,
};

/* Objetos do X2 para os aprimoramentos visuais: ver mmx2_glow.h. */
#include "mmx2_glow.h"

#include <stdlib.h>

#include "mmx2_sprites.h"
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

static int category(uint16_t obj, const uint8_t *ram) {
  if (obj == PLAYER_OBJ) return MMX_GLOW_PLAYER;
  if (obj == CHARGE_OBJ) return MMX_GLOW_CHARGE;
  if (obj >= SHOT_FIRST && obj < SHOT_END) return MMX_GLOW_XSHOT;
  uint8_t t = ram[obj + MMX_OBJ_TYPE];
  if (obj >= ESHOT_FIRST && obj < ESHOT_END) return MMX_GLOW_ESHOT;
  if (obj >= ITEM_FIRST && obj < ITEM_END) return t == 0x01 || t == 0x05 || t == 0x0B ? MMX_GLOW_ITEM : MMX_GLOW_NONE;
  if (obj >= FX_FIRST && obj < FX_END) return t == 0x01 || t == 0x02 || t == 0x0B ? MMX_GLOW_FX : MMX_GLOW_NONE;
  return MMX_GLOW_NONE;
}

static bool dashing(const uint8_t *ram) {
  int16_t speed = (int16_t)ram16(ram, PLAYER_OBJ + PLAYER_SPEED);
  return ram[PLAYER_OBJ + PLAYER_STATE] == STATE_DASH || abs(speed) >= DASH_SPEED;
}

const MmxGlowGame g_mmx2_glow = {
    .playing = mmx2_playing,
    .category = category,
    .dashing = dashing,
    .player = PLAYER_OBJ,
    .charge = CHARGE_OBJ,
    .shot_first = SHOT_FIRST,
    .shot_end = SHOT_END,
    .cam_x = 0x1E5D,
    .cam_y = 0x1E60,
    .stage = 0x1FAD,
};

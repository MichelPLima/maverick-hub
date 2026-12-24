/* Objetos do X1 para os aprimoramentos visuais: ver mmx1_glow.h. */
#include "mmx1_glow.h"

#include <stdlib.h>

#include "mmx1_scenery.h"
#include "mmx1_sprites.h"
#include "mmx_sprites.h"

/* Objetos (todos com +0 vivo, +5 x e +8 y no mapa, 16 bits, e +$0A tipo). */
#define PLAYER_OBJ 0x0BA8   /* o X: cabeça; o resto do corpo em $0C38, $0C58 e $0C78 */
#define PLAYER_STATE 0x02   /* 4 andando, 6 no ar, $0E parede, $14 dash */
#define PLAYER_SPEED 0x1C   /* velocidade x, 16 bits com sinal: $178 andando, $375 no dash */
#define STATE_DASH 0x14
#define DASH_SPEED 0x300
/* Montado na Ride Armor: o X fica com +2 = $2C e a mesma posição (+5, +8) do
 * objeto da armadura (visto em $0E18 na fase do Chill Penguin, entre a carga
 * e os tiros). A velocidade do X fica parada no valor de antes de subir; o
 * dash é o da armadura: +2 = $0E e velocidade x em +$1A ($178 andando, $400
 * no dash). Ver docs/context/mmx1-brilho.md, "Rastro do dash". */
#define STATE_RIDE 0x2C
#define RIDE_STATE_DASH 0x0E
#define RIDE_SPEED 0x1A
#define RIDE_FIRST (CHARGE_OBJ + 1)
#define RIDE_END SHOT_FIRST
#define CHARGE_OBJ 0x0C98   /* faíscas da carga do buster (só durante a carga) */
#define SHOT_FIRST 0x1228   /* tiros do X: 8 x $40 */
#define SHOT_END 0x1428
#define ESHOT_FIRST 0x1428  /* tiros dos inimigos: 8 x $40 */
#define ESHOT_END 0x1628
#define ITEM_FIRST 0x1628   /* itens e outros (fila 0): 16 x $30 */
#define ITEM_END 0x1928
#define FX_FIRST 0x1928     /* efeitos, veículos do cenário: 31 x $20 */
#define FX_END 0x1D08

static uint16_t s_ride_obj; /* armadura em que o X está montado (0 = nenhuma) */

static uint16_t ram16(const uint8_t *ram, int a) { return (uint16_t)(ram[a] | ram[a + 1] << 8); }

/* Tipos (+$0A) vistos nas oito fases e na introdução (ver
 * docs/context/mmx1-brilho.md, "Objetos"): nos tiros dos inimigos ficam de
 * fora os objetos físicos; nas outras duas filas só entram os da lista. */
static int category(uint16_t obj, const uint8_t *ram) {
  if (obj == PLAYER_OBJ || obj == 0x0C38 || obj == 0x0C58 || obj == 0x0C78) return MMX_GLOW_PLAYER;
  /* A Ride Armor com o X dentro conta como parte do X (aura e rastro). */
  if (obj >= RIDE_FIRST && obj < RIDE_END && ram[PLAYER_OBJ + PLAYER_STATE] == STATE_RIDE &&
      ram16(ram, obj + MMX_OBJ_X) == ram16(ram, PLAYER_OBJ + MMX_OBJ_X) &&
      ram16(ram, obj + MMX_OBJ_Y) == ram16(ram, PLAYER_OBJ + MMX_OBJ_Y)) {
    s_ride_obj = obj;
    return MMX_GLOW_PLAYER;
  }
  if (obj == CHARGE_OBJ) return MMX_GLOW_CHARGE;
  if (obj >= SHOT_FIRST && obj < SHOT_END) return MMX_GLOW_XSHOT;
  uint8_t t = ram[obj + MMX_OBJ_TYPE];
  if (obj >= ESHOT_FIRST && obj < ESHOT_END && (obj - ESHOT_FIRST) % 0x40 == 0)
    return t == 0x08 || t == 0x22 || t == 0x25 ? MMX_GLOW_NONE : MMX_GLOW_ESHOT; /* barril, pedra, paraquedas */
  if (obj >= ITEM_FIRST && obj < ITEM_END && (obj - ITEM_FIRST) % 0x30 == 0)
    return t == 0x01 || t == 0x05 || t == 0x0B ? MMX_GLOW_ITEM : MMX_GLOW_NONE; /* cápsula, sub-tanque, coração */
  if (obj >= FX_FIRST && obj < FX_END && (obj - FX_FIRST) % 0x20 == 0)
    return t == 0x01 || t == 0x02 || t == 0x0B ? MMX_GLOW_FX : MMX_GLOW_NONE; /* faísca, explosão, estouro */
  return MMX_GLOW_NONE;
}

/* O X no dash (ou no pulo com a velocidade do dash). */
static bool dashing(const uint8_t *ram) {
  if (ram[PLAYER_OBJ + PLAYER_STATE] == STATE_RIDE) {
    /* Montado: vale o dash da armadura (a velocidade do X fica parada). */
    uint16_t a = s_ride_obj;
    if (!a || !ram[a + MMX_OBJ_ALIVE]) return false;
    int16_t ride_speed = (int16_t)ram16(ram, a + RIDE_SPEED);
    return ram[a + PLAYER_STATE] == RIDE_STATE_DASH || abs(ride_speed) >= DASH_SPEED;
  }
  s_ride_obj = 0;
  int16_t speed = (int16_t)ram16(ram, PLAYER_OBJ + PLAYER_SPEED);
  return ram[PLAYER_OBJ + PLAYER_STATE] == STATE_DASH || abs(speed) >= DASH_SPEED;
}

const MmxGlowGame g_mmx1_glow = {
    .playing = mmx1_playing,
    .category = category,
    .dashing = dashing,
    .scenery = mmx1_scenery_tables,
    .player = PLAYER_OBJ,
    .charge = CHARGE_OBJ,
    .shot_first = SHOT_FIRST,
    .shot_end = SHOT_END,
    .cam_x = 0x1E4D,
    .cam_y = 0x1E50,
    .stage = 0x1F7A,
};

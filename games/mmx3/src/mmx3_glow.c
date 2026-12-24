/* Objetos do X3 para os aprimoramentos visuais: ver mmx3_glow.h. */
#include "mmx3_glow.h"

#include <stdlib.h>

#include "mmx3_scenery.h"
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
#define OBJ_SUBTYPE 0x0B

static uint16_t ram16(const uint8_t *ram, int a) { return (uint16_t)(ram[a] | ram[a + 1] << 8); }

/* Tipos (+$0A) e subtipos (+$0B) vistos nas quinze fases e nas lutas com os
 * chefes (docs/context/mmx3-motor.md, "Objetos"). Tiros dos inimigos: só os
 * de energia brilham; mísseis, brocas, minas, socos e escudos, não. */
static bool energy_shot(uint8_t t, uint8_t sub) {
  switch (t) {
    case 0x05: /* orbe rosa das paredes */
    case 0x06: /* bola roxa */
    case 0x09: /* choque */
    case 0x0A: /* choque que cai do teto */
    case 0x12: /* laser */
    case 0x1D: /* orbe e lâmina do Godkarmachine O'Inary */
    case 0x22: /* Gravity Well (Gravity Beetle) */
    case 0x23: /* Acid Burst (Toxic Seahorse) */
    case 0x25: /* Ray Splasher (Neon Tiger) */
    case 0x27: /* Triad Thunder (Volt Catfish) */
    case 0x2A: /* anéis e bolas de fogo do Bit */
      return true;
    case 0x1A: /* Volt Kurageil: 0 míssil, 2 orbes */
      return sub == 2;
    case 0x2C: /* Sigma: 0 escudo, 2 e 4 fogo, 6 mina, 8 míssil */
      return sub == 2 || sub == 4;
  }
  return false;
}

static bool light_effect(uint8_t t, uint8_t sub) {
  switch (t) {
    case 0x02: /* explosão */
    case 0x0B: /* estouro no X */
    case 0x0E: /* energia que se solta de chefe derrotado */
    case 0x1C: /* carga na boca do Blizzard Buffalo */
    case 0x2D: /* mira e raio dos holofotes */
    case 0x34: /* tiro carregado que se desfaz */
      return true;
    case 0x09: /* 1 clarão na boca da arma; 0 fumaça da Ride Armor */
      return sub == 1;
  }
  return false;
}

static int category(uint16_t obj, const uint8_t *ram) {
  if (obj == PLAYER_OBJ) return MMX_GLOW_PLAYER;
  if (obj == CHARGE_OBJ) return MMX_GLOW_CHARGE;
  if (obj >= SHOT_FIRST && obj < SHOT_END) return MMX_GLOW_XSHOT;
  uint8_t t = ram[obj + MMX_OBJ_TYPE];
  if (obj >= ESHOT_FIRST && obj < ESHOT_END)
    return energy_shot(t, ram[obj + OBJ_SUBTYPE]) ? MMX_GLOW_ESHOT : MMX_GLOW_NONE;
  /* Energia de arma, vida, sub-tanque e coração. */
  if (obj >= ITEM_FIRST && obj < ITEM_END)
    return t == 0x01 || t == 0x02 || t == 0x05 || t == 0x0B ? MMX_GLOW_ITEM : MMX_GLOW_NONE;
  if (obj >= FX_FIRST && obj < FX_END) return light_effect(t, ram[obj + OBJ_SUBTYPE]) ? MMX_GLOW_FX : MMX_GLOW_NONE;
  return MMX_GLOW_NONE;
}

static bool dashing(const uint8_t *ram) {
  int16_t speed = (int16_t)ram16(ram, PLAYER_OBJ + PLAYER_SPEED);
  return ram[PLAYER_OBJ + PLAYER_STATE] == STATE_DASH || abs(speed) >= DASH_SPEED;
}

const MmxGlowGame g_mmx3_glow = {
    .playing = mmx_cx4_playing,
    .category = category,
    .dashing = dashing,
    .scenery = mmx3_scenery_tables,
    .player = PLAYER_OBJ,
    .charge = CHARGE_OBJ,
    .shot_first = SHOT_FIRST,
    .shot_end = SHOT_END,
    .cam_x = 0x1E5D,
    .cam_y = 0x1E60,
    .stage = 0x1FAE,
};

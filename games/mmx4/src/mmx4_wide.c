/* Ver mmx4_wide.h. Endereços e rotinas: docs/context/mmx4-motor.md. */
#include "mmx4_wide.h"

#include "mmx4_ram.h"

static int s_extra;

/* --- "está na tela?" ------------------------------------------------------------
 *
 * Quase todo objeto pergunta se está na tela (com alguma folga) para continuar
 * vivo e ser desenhado. As cinco rotinas do jogo fazem a mesma conta com
 * folgas diferentes; aqui a folga dos lados cresce com a margem. */

/* Os gatilhos (objetos invisíveis que travam a câmera, trocam a música...)
 * ficam com a conta original. */
static bool is_trigger(uint32_t obj) {
  return obj - X4_EFFECT_OBJECTS < X4_EFFECT_COUNT * X4_EFFECT_SIZE;
}

static bool in_reach(const Psx *p, uint32_t obj, int mx, int my) {
  int x = x4_s16(p, obj + 0xA), y = x4_s16(p, obj + 0xE), bg = (int8_t)x4_u8(p, obj + 0x14);
  if (bg >= 0) {
    x -= x4_s16(p, X4_LAYERS + (uint32_t)bg * X4_LAYER_SIZE + 0xA);
    y -= x4_s16(p, X4_LAYERS + (uint32_t)bg * X4_LAYER_SIZE + 0xE);
  }
  /* o jogo faz a conta em 16 bits, sem sinal */
  mx += s_extra;
  return (uint16_t)(x + mx) < 320 + 2 * mx && (uint16_t)(y + my) < 240 + 2 * my;
}

static bool widened(const Psx *p) { return s_extra > 0 && !is_trigger(p->r[4]); }

static void done(Psx *p, uint32_t v0) {
  p->r[2] = v0;
  p->pc = p->r[31];
  p->cycles += 40; /* mais ou menos o que a original gasta */
}

static PsxBlockFn s_far, s_off, s_on, s_update, s_update_far, s_quad, s_spawn, s_lights;

static void on_is_far(Psx *p) {
  if (widened(p)) done(p, !in_reach(p, p->r[4], 64, 64));
  else x4_original(p, s_far);
}
static void on_is_off(Psx *p) {
  if (widened(p)) done(p, !in_reach(p, p->r[4], (int16_t)p->r[5], (int16_t)p->r[6]));
  else x4_original(p, s_off);
}
static void set_on_screen(Psx *p, bool on) {
  psx_wr8(p, p->r[4] + 3, on, 0);
  done(p, on);
}
static void on_update(Psx *p) {
  if (widened(p)) set_on_screen(p, in_reach(p, p->r[4], 32, 32));
  else x4_original(p, s_on);
}
static void on_update_margin(Psx *p) {
  if (widened(p)) set_on_screen(p, in_reach(p, p->r[4], (int16_t)p->r[5], (int16_t)p->r[6]));
  else x4_original(p, s_update);
}
static void on_update_far(Psx *p) {
  if (widened(p)) set_on_screen(p, in_reach(p, p->r[4], 96, 80));
  else x4_original(p, s_update_far);
}

/* Quadrilátero liso: na tela se algum canto está nela. */
static void on_quad(Psx *p) {
  uint32_t q = p->r[4];
  int bg = (int8_t)x4_u8(p, q + 0x37);
  if (!s_extra) {
    x4_original(p, s_quad);
    return;
  }
  int x = x4_s16(p, q + 0xA), y = x4_s16(p, q + 0xE);
  if (bg >= 0) {
    x -= x4_s16(p, X4_LAYERS + (uint32_t)bg * X4_LAYER_SIZE + 0xA);
    y -= x4_s16(p, X4_LAYERS + (uint32_t)bg * X4_LAYER_SIZE + 0xE);
  }
  bool on = false;
  for (uint32_t i = 0; i < 4 && !on; i++) {
    int vx = x + x4_s16(p, q + 0x16 + i * 8), vy = y + x4_s16(p, q + 0x1A + i * 8);
    on = (uint16_t)(vx + s_extra) < 320 + 2 * s_extra && (uint16_t)vy < 240;
  }
  set_on_screen(p, on);
}

/* --- surgimento --------------------------------------------------------------------- */

/* A rotina varre a lista da fase e cria o que está num retângulo do mapa:
 * a0 a a3 = esquerda, direita, cima, baixo; quinto argumento = direção
 * (0 tudo, 1 direita, 2 esquerda, 3 baixo, 4 cima). Com widescreen são duas
 * varreduras: a dos objetos, contada da beira da tela larga, e a dos
 * gatilhos, no lugar original. O que não é da vez fica marcado como já
 * criado enquanto isso. */
#define SPAWN 0x80028FECu
#define RECORD_TRIGGER 3
#define RECORDS_MAX 1024

static void scan(Psx *p, bool triggers, const uint32_t a[4], uint32_t ra) {
  static uint32_t hidden[RECORDS_MAX];
  uint32_t n = 0, area = x4_u8(p, X4_STAGE) * 2u + x4_u8(p, X4_AREA);
  uint32_t rec = x4_u32(p, X4_RECORD_LISTS + area * 4u);
  for (uint32_t i = 0; i < RECORDS_MAX && x4_u8(p, rec + 3) != 0xFF; i++, rec += 8) {
    uint8_t flags = x4_u8(p, rec);
    if ((x4_u8(p, rec + 3) == RECORD_TRIGGER) == triggers || (flags & 0x80)) continue;
    psx_wr8(p, rec, flags | 0x80u, 0);
    hidden[n++] = rec;
  }
  for (int i = 0; i < 4; i++) p->r[4 + i] = a[i];
  x4_call(p, SPAWN, s_spawn, ra);
  while (n) {
    rec = hidden[--n];
    psx_wr8(p, rec, x4_u8(p, rec) & 0x7Fu, 0);
  }
}

static void on_spawn(Psx *p) {
  if (!s_extra) {
    x4_original(p, s_spawn);
    return;
  }
  const uint32_t ra = p->r[31], a[4] = {p->r[4], p->r[5], p->r[6], p->r[7]};
  uint32_t dir = x4_u8(p, p->r[29] + 0x10), wide[4] = {a[0], a[1], a[2], a[3]};
  const uint32_t e = (uint32_t)s_extra;
  wide[0] = dir == 1 ? wide[0] + e : wide[0] - e;
  wide[1] = dir == 2 ? wide[1] - e : wide[1] + e;
  scan(p, false, wide, ra);
  scan(p, true, a, ra);
}

/* Holofotes da fase de introdução: outra lista, com o mesmo tipo de
 * retângulo em a0 e a1. */
static void on_lights(Psx *p) {
  p->r[4] -= (uint32_t)s_extra;
  p->r[5] += (uint32_t)s_extra;
  x4_original(p, s_lights);
}

void mmx4_wide_install(PsxBlockFn *table) {
  x4_hook(table, 0x8002B160, on_is_far, &s_far);
  x4_hook(table, 0x8002B1E8, on_is_off, &s_off);
  x4_hook(table, 0x8002B288, on_update, &s_on);
  x4_hook(table, 0x8002B318, on_update_margin, &s_update);
  x4_hook(table, 0x8002B3C0, on_update_far, &s_update_far);
  x4_hook(table, 0x800D46F4, on_quad, &s_quad);
  x4_hook(table, SPAWN, on_spawn, &s_spawn);
  x4_hook(table, 0x800B6EB4, on_lights, &s_lights);
}

void mmx4_wide_set(int extra) { s_extra = extra; }

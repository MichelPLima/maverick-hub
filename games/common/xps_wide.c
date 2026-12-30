/* Ver xps_wide.h. */
#include "xps_wide.h"

static const XpsGame *s_game;
static int s_extra;

/* --- "está na tela?" ------------------------------------------------------------
 *
 * Quase todo objeto pergunta se está na tela (com alguma folga) para continuar
 * vivo e ser desenhado. As cinco rotinas do jogo fazem a mesma conta com
 * folgas diferentes; aqui a folga dos lados cresce com a margem. */

/* Os gatilhos (objetos invisíveis que travam a câmera, trocam a música...)
 * ficam com a conta original. */
static bool is_trigger(uint32_t obj) { return obj - s_game->effects < s_game->effects_size; }

/* Posição na tela de quem está em x, y da camada bg (negativa: já é da tela). */
static void to_screen(const Psx *p, int bg, int *x, int *y) {
  if (bg < 0) return;
  *x -= xps_s16(p, s_game->layers + (uint32_t)bg * XPS_LAYER_SIZE + 0xA);
  *y -= xps_s16(p, s_game->layers + (uint32_t)bg * XPS_LAYER_SIZE + 0xE);
}

static bool in_reach(const Psx *p, uint32_t obj, int mx, int my) {
  int x = xps_s16(p, obj + 0xA), y = xps_s16(p, obj + 0xE);
  to_screen(p, xps_s8(p, obj + 0x14), &x, &y);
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

static PsxBlockFn s_far, s_off, s_on, s_update, s_update_far, s_quad, s_spawn;

static void on_is_far(Psx *p) {
  if (widened(p)) done(p, !in_reach(p, p->r[4], 64, 64));
  else xps_original(p, s_far);
}
static void on_is_off(Psx *p) {
  if (widened(p)) done(p, !in_reach(p, p->r[4], (int16_t)p->r[5], (int16_t)p->r[6]));
  else xps_original(p, s_off);
}
static void set_on_screen(Psx *p, bool on) {
  psx_wr8(p, p->r[4] + 3, on, 0);
  done(p, on);
}
static void on_update(Psx *p) {
  if (widened(p)) set_on_screen(p, in_reach(p, p->r[4], 32, 32));
  else xps_original(p, s_on);
}
static void on_update_margin(Psx *p) {
  if (widened(p)) set_on_screen(p, in_reach(p, p->r[4], (int16_t)p->r[5], (int16_t)p->r[6]));
  else xps_original(p, s_update);
}
static void on_update_far(Psx *p) {
  if (widened(p)) set_on_screen(p, in_reach(p, p->r[4], 96, 80));
  else xps_original(p, s_update_far);
}

/* Quadrilátero liso: na tela se algum canto está nela. */
static void on_quad(Psx *p) {
  uint32_t q = p->r[4];
  if (!s_extra) {
    xps_original(p, s_quad);
    return;
  }
  int x = xps_s16(p, q + 0xA), y = xps_s16(p, q + 0xE);
  to_screen(p, xps_s8(p, q + 0x37), &x, &y);
  bool on = false;
  for (uint32_t i = 0; i < 4 && !on; i++) {
    int vx = x + xps_s16(p, q + 0x16 + i * 8), vy = y + xps_s16(p, q + 0x1A + i * 8);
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
 * criado enquanto isso.
 *
 * Um registro tem 8 bytes: +0 marcas (bit 0: criado, bit 7: ignorar), +1 tipo,
 * +2 subtipo, +3 espécie, +4 x, +6 y. */
#define RECORD_TRIGGER 3
#define RECORDS_MAX 1024

/* No X5 os inimigos (espécies 0 a 2) guardam nos bits altos de +3 quantas
 * vezes entraram e saíram do alcance, e é isso que decide se voltam a nascer.
 * A rotina conta a saída pela tela original: dentro da margem nova ainda não
 * é saída. */
static bool left_reach(const Psx *p, uint32_t rec, uint8_t before) {
  uint8_t now = xps_u8(p, rec + 3);
  if (!(before & 0x10) || (before & 0xFu) >= RECORD_TRIGGER || now != before + 0x10) return true;
  int x = xps_s16(p, rec + 4) - xps_s16(p, s_game->layers + 0xA);
  int y = xps_s16(p, rec + 6) - xps_s16(p, s_game->layers + 0xE);
  return x < -48 - s_extra || x > 368 + s_extra || y < -48 || y > 288;
}

static void scan(Psx *p, bool triggers, const uint32_t a[4], uint32_t ra) {
  static uint32_t hidden[RECORDS_MAX];
  static uint8_t before[RECORDS_MAX];
  uint32_t area = xps_u8(p, s_game->engine + XPS_STAGE) * 2u + xps_u8(p, s_game->engine + XPS_AREA);
  const uint32_t first = xps_u32(p, s_game->record_lists + area * 4u);
  uint32_t n = 0, count = 0;
  for (uint32_t rec = first; count < RECORDS_MAX && xps_u8(p, rec + 3) != s_game->record_end; count++, rec += 8) {
    uint8_t flags = xps_u8(p, rec);
    before[count] = xps_u8(p, rec + 3);
    if ((before[count] == RECORD_TRIGGER) == triggers || (flags & 0x80)) continue;
    psx_wr8(p, rec, flags | 0x80u, 0);
    hidden[n++] = rec;
  }
  for (int i = 0; i < 4; i++) p->r[4 + i] = a[i];
  xps_call(p, s_game->spawn, s_spawn, ra);
  while (n) {
    uint32_t rec = hidden[--n];
    psx_wr8(p, rec, xps_u8(p, rec) & 0x7Fu, 0);
  }
  if (!s_game->tiles_v2 || triggers) return;
  for (uint32_t i = 0; i < count; i++)
    if (!left_reach(p, first + i * 8u, before[i])) psx_wr8(p, first + i * 8u + 3, before[i], 0);
}

static void on_spawn(Psx *p) {
  if (!s_extra) {
    xps_original(p, s_spawn);
    return;
  }
  const uint32_t ra = p->r[31], a[4] = {p->r[4], p->r[5], p->r[6], p->r[7]};
  uint32_t dir = xps_u8(p, p->r[29] + 0x10), wide[4] = {a[0], a[1], a[2], a[3]};
  const uint32_t e = (uint32_t)s_extra;
  wide[0] = dir == 1 ? wide[0] + e : wide[0] - e;
  wide[1] = dir == 2 ? wide[1] - e : wide[1] + e;
  scan(p, false, wide, ra);
  scan(p, true, a, ra);
}

void xps_wide_install(PsxBlockFn *table, const XpsGame *game) {
  s_game = game;
  xps_hook(table, game->is_far, on_is_far, &s_far);
  xps_hook(table, game->is_off, on_is_off, &s_off);
  xps_hook(table, game->update, on_update, &s_on);
  xps_hook(table, game->update_margin, on_update_margin, &s_update);
  xps_hook(table, game->update_far, on_update_far, &s_update_far);
  xps_hook(table, game->update_quad, on_quad, &s_quad);
  xps_hook(table, game->spawn, on_spawn, &s_spawn);
}

void xps_wide_set(int extra) { s_extra = extra; }
int xps_wide_extra(void) { return s_extra; }

/* Ver mmx6_rules.h. */
#include "mmx6_rules.h"

#include "mmx6_ram.h"
#include "mmx6_reform.h"

static uint32_t s_mask;

void mmx6_rules_set(uint32_t mask) { s_mask = mask; }

static bool on(Mmx6Reform part) { return (s_mask >> part & 1u) != 0; }

/* --- prensa (Recycle Lab e Secret Lab 2) ----------------------------------------- */

#define FN_PRESS_WAIT 0x80047460u /* a0: a prensa, parada em cima ou embaixo */
#define STAGE_LABS 0x12u          /* Secret Lab 2, a rota do Zero */
#define PRESS_COUNT 0x14u         /* i16: quadros até se mexer */
#define PRESS_SPEED 0x18u         /* i32: positiva, vai descer */
#define PRESS_WARNING 26          /* dos 50 quadros que ela espera lá em cima */
#define PRESS_SHAKE 18u

#define FN_SHAKE 0x80029478u /* a0: quadros; a1, a2: quanto a tela anda em x e y */
#define FN_SOUND 0x80016C48u /* a0: banco; a1: som; a2: quem o faz, ou 0 */
#define BANK_COMMON 2u
#define SOUND_PRESS 0x22u /* o motor; no original, só quando ela sobe */

static PsxBlockFn s_press_wait;

static void on_press_wait(Psx *p) {
  const uint32_t press = p->r[4], back = p->r[31];
  const Mmx6Reform part = xps_u8(p, X6_STAGE) == STAGE_LABS ? MMX6_REFORM_LABS : MMX6_REFORM_RECYCLE;
  if (on(part) && (int32_t)xps_u32(p, press + PRESS_SPEED) > 0 && xps_s16(p, press + PRESS_COUNT) == PRESS_WARNING) {
    p->r[4] = BANK_COMMON;
    p->r[5] = SOUND_PRESS;
    p->r[6] = press;
    xps_call(p, FN_SOUND, NULL, FN_PRESS_WAIT);
    p->r[4] = PRESS_SHAKE;
    p->r[5] = p->r[6] = 1;
    xps_call(p, FN_SHAKE, NULL, FN_PRESS_WAIT);
    p->r[4] = press;
    p->r[31] = back;
  }
  xps_original(p, s_press_wait);
}

/* --- portais do Central Museum --------------------------------------------------- */

#define FN_FRAME 0x800293CCu /* a cada quadro de jogo */
#define STAGE_MUSEUM 5u
#define PORTAL_ROWS 0x800F5644u /* [12][4], u8: a sala de cada portal, de 0 a 7 */
#define PORTAL_ROW_COUNT 12u
#define PORTAL_ROW (X6_ENGINE + 0x30u)
#define PORTAL_STEP (X6_ENGINE + 0x31u) /* 0: nada sorteado; 1: os dois primeiros; 2: os quatro */
#define ROOMS 4u                        /* em cada andar: os portais 1 e 2 levam às quatro primeiras */
/* O prédio de onde os portais saem; as salas ficam fora disto. */
#define HALL_RIGHT 1300
#define HALL_BOTTOM 1400
#define SECOND_FLOOR 816

/* Os Reploids de cada sala: o primeiro e quantos. */
static const uint8_t k_rooms[2u * ROOMS][2] = {{64, 1}, {65, 2}, {77, 2}, {75, 2}, {67, 2}, {69, 2}, {73, 2}, {71, 2}};

static uint32_t missing(const Psx *p, uint32_t room) {
  uint32_t n = 0;
  for (uint32_t i = 0; i < k_rooms[room][1]; i++) {
    const uint32_t which = k_rooms[room][0] + i, states = xps_u8(p, X6_ENGINE + X6_GAME_REPLOIDS + which / 2u);
    n += (states >> which % 2u * 4u & 0xFu) != X6_REPLOID_RESCUED;
  }
  return n;
}

/* A linha da tabela que leva às duas salas do andar com mais gente por
 * resgatar; no empate, o relógio do jogo desempata. -1: ninguém falta. */
static int choose_row(const Psx *p, uint32_t floor) {
  int row = -1;
  uint32_t best = 0;
  const uint32_t turn = xps_u32(p, X6_FRAME_COUNTER) % PORTAL_ROW_COUNT;
  for (uint32_t i = 0; i < PORTAL_ROW_COUNT; i++) {
    const uint32_t r = (turn + i) % PORTAL_ROW_COUNT, at = PORTAL_ROWS + r * 4u + floor * 2u;
    const uint32_t first = xps_u8(p, at), second = xps_u8(p, at + 1);
    if (first / ROOMS != floor || second / ROOMS != floor) return -1; /* não é a tabela do original */
    /* a primeira sala vale mais: quem para no meio já passou pela mais cheia */
    const uint32_t score = missing(p, first) * 5u + missing(p, second) * 4u;
    if (score > best) best = score, row = (int)r;
  }
  return row;
}

static void aim_portals(Psx *p) {
  const uint8_t step = xps_u8(p, PORTAL_STEP);
  const int x = xps_s16(p, X6_PLAYER + X6_PLAYER_X), y = xps_s16(p, X6_PLAYER + X6_PLAYER_Y);
  if (step > 1u || x >= HALL_RIGHT || y >= HALL_BOTTOM || (step == 1u && y < SECOND_FLOOR)) return;
  const int row = choose_row(p, step);
  if (row < 0) return;
  psx_wr8(p, PORTAL_ROW, (uint32_t)row, 0);
  psx_wr8(p, PORTAL_STEP, step + 1u, 0);
}

static PsxBlockFn s_frame;

static void on_frame(Psx *p) {
  if (on(MMX6_REFORM_MUSEUM) && xps_u8(p, X6_ENGINE) == X6_PLAYING && xps_u8(p, X6_STAGE) == STAGE_MUSEUM && !xps_u8(p, X6_AREA)) aim_portals(p);
  xps_original(p, s_frame);
}

void mmx6_rules_install(PsxBlockFn *table) {
  xps_hook(table, FN_PRESS_WAIT, on_press_wait, &s_press_wait);
  xps_hook(table, FN_FRAME, on_frame, &s_frame);
}

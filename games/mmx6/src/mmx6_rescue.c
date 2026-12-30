/* Ver mmx6_rescue.h. */
#include "mmx6_rescue.h"

#include "mmx6_ram.h"
#include "psx_scene.h"

static bool s_enabled;

void mmx6_rescue_set_enabled(bool enabled) { s_enabled = enabled; }

/* --- o objeto do Reploid --------------------------------------------------------- */

#define FN_REPLOID 0x8004F834u      /* a0: o objeto; por quadro */
#define FN_REPLOID_GONE 0x8004F8A0u /* passo 8: o objeto sai de cena */
#define FN_SET_STATUS 0x8004FF00u   /* a0: número; a1: estado que vai para o memory card */
#define FROM_BEATEN 0x8004FBBCu     /* quem chama: o infectado acabou de perder a vida (s0) */

#define NUMBER 0x02u /* 0x80: sem número, não conta */
#define SHOWN 0x03u
#define STEP 0x04u /* 0: nasce; 1: espera; 6: infectado; 8: sai */
#define POS_X 0x0Au
#define POS_Y 0x0Eu
/* 1: o vírus pode vir atrás dele; 2: agarrado */
#define PREY 0x07u
/* Sem uso neste objeto. */
#define SEEN 0x9Cu  /* nosso, u16: quadros à vista */
#define HOME_X 0x98u /* nosso: onde ele esperava */
#define HOME_Y 0x9Au
#define BEATEN 0x9Eu /* nosso, u8: quadros até voltar */
#define BACK 0xFFu   /* no mesmo lugar: está voltando agora */

#define GRACE 360u     /* 6 segundos à vista antes de o vírus poder agarrar */
#define IMMUNE 0xFFFFu /* já foi solto uma vez: o vírus não volta a ele */
#define EXPLOSION 40u

static bool in_view(const Psx *p, uint32_t reploid) {
  const int x = xps_s16(p, reploid + POS_X) - xps_s16(p, X6_LAYERS + 0xA), y = xps_s16(p, reploid + POS_Y) - xps_s16(p, X6_LAYERS + 0xE);
  return x > 0 && x < PSX_SCREEN_W && y > 0 && y < PSX_SCREEN_H;
}

static PsxBlockFn s_reploid, s_gone, s_set_status;

static void on_reploid(Psx *p) {
  const uint32_t reploid = p->r[4];
  const uint8_t before = xps_u8(p, reploid + STEP);
  if (!s_enabled || before > 1u || xps_u8(p, reploid + NUMBER) == 0x80u) {
    xps_original(p, s_reploid);
    return;
  }
  uint32_t seen = xps_u16(p, reploid + SEEN);
  if (!before) { /* a memória do objeto pode ter sobras de outro */
    seen = xps_u8(p, reploid + BEATEN) == BACK ? IMMUNE : 0;
    psx_wr8(p, reploid + BEATEN, 0, 0);
  }
  xps_call(p, FN_REPLOID, s_reploid, p->r[31]);
  if (xps_u8(p, reploid + STEP) != 1u) return;
  if (!before) {
    psx_wr16(p, reploid + HOME_X, xps_u16(p, reploid + POS_X), 0);
    psx_wr16(p, reploid + HOME_Y, xps_u16(p, reploid + POS_Y), 0);
  }
  if (seen < GRACE && in_view(p, reploid) && ++seen == GRACE) psx_wr8(p, reploid + PREY, 1, 0);
  if (seen != GRACE) psx_wr8(p, reploid + PREY, 0, 0);
  psx_wr16(p, reploid + SEEN, seen, 0);
}

static void on_set_status(Psx *p) {
  if (s_enabled && p->r[31] == FROM_BEATEN && p->r[5] == X6_REPLOID_DEAD) {
    p->r[5] = X6_REPLOID_WAITING;
    psx_wr8(p, p->r[16] + BEATEN, EXPLOSION, 0);
  }
  xps_original(p, s_set_status);
}

static void on_gone(Psx *p) {
  const uint32_t reploid = p->r[4];
  const uint8_t left = xps_u8(p, reploid + BEATEN);
  if (!s_enabled || !left || left > EXPLOSION) {
    xps_original(p, s_gone);
    return;
  }
  if (left > 1u) {
    psx_wr8(p, reploid + BEATEN, left - 1u, 0);
  } else {
    psx_wr16(p, reploid + POS_X, xps_u16(p, reploid + HOME_X), 0);
    psx_wr16(p, reploid + POS_Y, xps_u16(p, reploid + HOME_Y), 0);
    psx_wr8(p, reploid + BEATEN, BACK, 0);
    psx_wr8(p, reploid + STEP, 0, 0);
  }
  p->pc = p->r[31];
}

void mmx6_rescue_install(PsxBlockFn *table) {
  xps_hook(table, FN_REPLOID, on_reploid, &s_reploid);
  xps_hook(table, FN_REPLOID_GONE, on_gone, &s_gone);
  xps_hook(table, FN_SET_STATUS, on_set_status, &s_set_status);
}

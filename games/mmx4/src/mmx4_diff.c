/* Ver mmx4_diff.h. */
#include "mmx4_diff.h"

#include "mmx4_ram.h"
#include "xps_diff.h"

/* A armadura do corpo corta o dano em dois terços, com 1 de mínimo. */
static int through_armor(const Psx *p, int dmg) {
  if (!(x4_u8(p, X4_PLAYER + 0xA7) & 2)) return dmg;
  return dmg < 3 ? 1 : dmg / 3 * 2;
}

static int player_damage(int dmg, bool kill) { return kill ? 0x7F : xps_diff_player(dmg); }

/* --- jogador ----------------------------------------------------------------- */

#define X4_FN_CONTACT 0x8002D9BCu

static PsxBlockFn s_contact, s_direct;

/* Encostou em algo que machuca (a0: inimigo ou tiro, dano em +0x60). A rotina
 * tira o dano da vida, do jogador ou do veículo em que ele está, e devolve se
 * machucou. A vida é refeita depois dela. */
static void on_contact(Psx *p) {
  if (xps_diff_original()) {
    x4_original(p, s_contact);
    return;
  }
  const bool riding = x4_u8(p, X4_PLAYER + 0xC5) & 0x80;
  /* A moto divide a vida com o jogador; a armadura de combate tem a dela e
   * não morre com ele no Pesadelo. */
  const bool mech = riding && x4_u8(p, X4_RIDE + 1) == 1;
  const uint32_t hp = (riding ? X4_RIDE : X4_PLAYER) + 0x5Cu;
  const int before = x4_u8(p, hp);
  int dmg = x4_u8(p, p->r[4] + 0x60);
  if (!riding && dmg) dmg = through_armor(p, dmg);
  x4_call(p, X4_FN_CONTACT, s_contact, p->r[31]);
  if (!p->r[2] || !dmg || (before & 0x80)) return;
  if (dmg >= 0x80) return;
  int left = before - player_damage(dmg, xps_diff_kills() && !mech);
  psx_wr8(p, hp, left > 0 ? (uint32_t)left | 0x80u : 0x80u, 0);
}

/* Dano direto (a0), sem objeto: agarrões e afins. */
static void on_direct(Psx *p) {
  int dmg = (int8_t)p->r[4], hp = x4_u8(p, X4_PLAYER + 0x5C);
  if (!xps_diff_original() && dmg > 0 && hp < 0x80) {
    dmg = through_armor(p, dmg);
    int want = player_damage(dmg, xps_diff_kills());
    if (want > hp) want = hp;
    /* a rotina faz vida - dano, em 8 bits */
    psx_wr8(p, X4_PLAYER + 0x5C, (uint32_t)(hp - want + dmg) & 0xFFu, 0);
  }
  x4_original(p, s_direct);
}

/* --- inimigos ------------------------------------------------------------------ */

static const XpsDiffEnemies k_enemies = {X4_MAIN_OBJECTS, X4_MAIN_COUNT, X4_MAIN_SIZE, 0x8002DE30u, NULL};

void mmx4_diff_install(PsxBlockFn *table) {
  x4_hook(table, X4_FN_CONTACT, on_contact, &s_contact);
  x4_hook(table, 0x80036470, on_direct, &s_direct);
  xps_diff_install(table, &k_enemies);
}

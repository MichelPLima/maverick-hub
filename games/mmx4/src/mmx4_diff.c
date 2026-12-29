/* Ver mmx4_diff.h. */
#include "mmx4_diff.h"

#include <string.h>

#include "mmx4_ram.h"

typedef struct Level {
  const char *name;
  int p_num, p_den; /* dano no jogador */
  int e_num, e_den; /* dano nos inimigos */
  bool kill;        /* o primeiro dano mata */
} Level;

static const Level k_levels[] = {
    {"very_easy", 1, 3, 3, 1, false}, {"easy", 1, 2, 2, 1, false},     {"normal", 1, 1, 1, 1, false},
    {"hard", 2, 1, 1, 2, false},      {"nightmare", 1, 1, 1, 2, true},
};
#define LEVELS (sizeof(k_levels) / sizeof(k_levels[0]))

static const Level *s_level = &k_levels[2];
/* Resto das frações, para o dano fraco não sumir nem ficar inteiro. */
static int s_player_rest, s_enemy_rest[X4_MAIN_COUNT];

static bool original(void) { return s_level == &k_levels[2]; }

static int scale(int dmg, int num, int den, int *rest) {
  int total = dmg * num + *rest;
  *rest = total % den;
  return total / den;
}

/* A armadura do corpo corta o dano em dois terços, com 1 de mínimo. */
static int through_armor(const Psx *p, int dmg) {
  if (!(x4_u8(p, X4_PLAYER + 0xA7) & 2)) return dmg;
  return dmg < 3 ? 1 : dmg / 3 * 2;
}

static int player_damage(int dmg, bool kill) {
  if (kill) return 0x7F;
  int n = scale(dmg, s_level->p_num, s_level->p_den, &s_player_rest);
  return n > 0x7F ? 0x7F : n;
}

/* --- jogador ----------------------------------------------------------------- */

#define X4_FN_CONTACT 0x8002D9BCu

static PsxBlockFn s_contact, s_direct, s_hit;

/* Encostou em algo que machuca (a0: inimigo ou tiro, dano em +0x60). A rotina
 * tira o dano da vida, do jogador ou do veículo em que ele está, e devolve se
 * machucou. A vida é refeita depois dela. */
static void on_contact(Psx *p) {
  if (original()) {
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
  int left = before - player_damage(dmg, s_level->kill && !mech);
  psx_wr8(p, hp, left > 0 ? (uint32_t)left | 0x80u : 0x80u, 0);
}

/* Dano direto (a0), sem objeto: agarrões e afins. */
static void on_direct(Psx *p) {
  int dmg = (int8_t)p->r[4], hp = x4_u8(p, X4_PLAYER + 0x5C);
  if (!original() && dmg > 0 && hp < 0x80) {
    dmg = through_armor(p, dmg);
    int want = player_damage(dmg, s_level->kill);
    if (want > hp) want = hp;
    /* a rotina faz vida - dano, em 8 bits */
    psx_wr8(p, X4_PLAYER + 0x5C, (uint32_t)(hp - want + dmg) & 0xFFu, 0);
  }
  x4_original(p, s_direct);
}

/* --- inimigos ------------------------------------------------------------------ */

/* Um tiro (a1) acertou um objeto (a0). A tabela em +0x58 dá, por tiro, a
 * reação (2: atravessa; -1: não sofre) e o dano. */
static void on_hit(Psx *p) {
  const uint32_t obj = p->r[4], shot = p->r[5], slot = (obj - X4_MAIN_OBJECTS) / X4_MAIN_SIZE;
  if (original() || obj < X4_MAIN_OBJECTS || slot >= X4_MAIN_COUNT) { /* paredes e blocos: como no original */
    x4_original(p, s_hit);
    return;
  }
  const uint32_t entry = x4_u32(p, obj + 0x58) + x4_u8(p, shot + 1) * 2u;
  const int reaction = (int8_t)x4_u8(p, entry), dmg = x4_u8(p, entry + 1), hp = (int8_t)x4_u8(p, obj + 0x5C);
  const uint8_t strike = x4_u8(p, shot + 0x64);
  const bool again = strike && strike == x4_u8(p, obj + 0x65); /* o mesmo golpe não conta duas vezes */
  if (!again && reaction != 2 && reaction != -1 && dmg > 0 && dmg < 0x80 && hp > 0) {
    int want = scale(dmg, s_level->e_num, s_level->e_den, &s_enemy_rest[slot]);
    if (want > hp) want = hp;
    psx_wr8(p, obj + 0x5C, (uint32_t)(hp - want + dmg) & 0xFFu, 0);
  }
  x4_original(p, s_hit);
}

void mmx4_diff_install(PsxBlockFn *table) {
  x4_hook(table, X4_FN_CONTACT, on_contact, &s_contact);
  x4_hook(table, 0x80036470, on_direct, &s_direct);
  x4_hook(table, 0x8002DE30, on_hit, &s_hit);
}

void mmx4_diff_set(const char *name) {
  s_level = &k_levels[2];
  for (size_t i = 0; i < LEVELS; i++)
    if (strcmp(name, k_levels[i].name) == 0) s_level = &k_levels[i];
  s_player_rest = 0;
  memset(s_enemy_rest, 0, sizeof(s_enemy_rest));
}

/* Ver xps_diff.h. */
#include "xps_diff.h"

#include <string.h>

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
static int s_player_rest, s_player_rest_was, s_enemy_rest[XPS_DIFF_ENEMIES];

static const XpsDiffEnemies *s_enemies;
static PsxBlockFn s_hit;

void xps_diff_set(const char *name) {
  s_level = &k_levels[2];
  for (size_t i = 0; i < LEVELS; i++)
    if (strcmp(name, k_levels[i].name) == 0) s_level = &k_levels[i];
  s_player_rest = s_player_rest_was = 0;
  memset(s_enemy_rest, 0, sizeof(s_enemy_rest));
}

bool xps_diff_original(void) { return s_level == &k_levels[2]; }
bool xps_diff_kills(void) { return s_level->kill; }

static int scale(int dmg, int num, int den, int *rest) {
  int total = dmg * num + *rest;
  *rest = total % den;
  return total / den;
}

int xps_diff_player(int dmg) {
  s_player_rest_was = s_player_rest;
  int n = scale(dmg, s_level->p_num, s_level->p_den, &s_player_rest);
  return n > 0x7F ? 0x7F : n;
}

void xps_diff_player_undo(void) { s_player_rest = s_player_rest_was; }

int xps_diff_table(const Psx *p, uint32_t table, uint32_t shot) {
  return xps_s8(p, table + xps_u8(p, shot + 1) * 2u + 1u);
}

/* A tabela de dano do objeto está em +0x58. A rotina decide se o golpe vale e tira o dano da vida (+0x5C, 8 bits
 * com sinal; zero ou menos mata): a vida é acertada antes, para ela matar só
 * quando deve, e refeita depois. */
static void on_hit(Psx *p) {
  const uint32_t obj = p->r[4], shot = p->r[5], slot = (obj - s_enemies->objects) / s_enemies->size;
  if (xps_diff_original() || obj < s_enemies->objects || slot >= s_enemies->count) { /* paredes e blocos: como no original */
    xps_original(p, s_hit);
    return;
  }
  const int dmg = (s_enemies->damage ? s_enemies->damage : xps_diff_table)(p, xps_u32(p, obj + 0x58), shot);
  const uint32_t at = obj + 0x5Cu;
  const int hp = xps_s8(p, at);
  if (dmg <= 0 || hp <= 0) {
    xps_original(p, s_hit);
    return;
  }
  int rest = s_enemy_rest[slot];
  const int left = hp - scale(dmg, s_level->e_num, s_level->e_den, &rest);
  /* Sobrou vida: folga de 1, porque há peças que somam 1 ao dano da tabela. */
  const uint8_t set = (uint8_t)(left > 0 ? left + dmg + (left < 0x7F) : dmg);
  psx_wr8(p, at, set, 0);
  xps_call(p, s_enemies->hit, s_hit, p->r[31]);
  const uint8_t after = xps_u8(p, at);
  if (after == set) { /* o golpe não valeu */
    psx_wr8(p, at, (uint32_t)hp & 0xFFu, 0);
    return;
  }
  if (left > 0) {
    psx_wr8(p, at, (uint32_t)left, 0);
    rest += ((uint8_t)(set - after) - dmg) * s_level->e_num;
  }
  s_enemy_rest[slot] = rest > 0 ? rest : 0;
}

void xps_diff_install(PsxBlockFn *table, const XpsDiffEnemies *e) {
  s_enemies = e;
  xps_hook(table, e->hit, on_hit, &s_hit);
}

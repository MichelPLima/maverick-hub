/* Dificuldade do X1, do X2 e do X3: ver mmx_diff.h e
 * docs/context/mmx1-dificuldade.md. */
#include "mmx_diff.h"

#include <stddef.h>
#include <string.h>

#include "snes_frame.h"
#include "snes_hooks.h"

#define RAM_DAMAGE 0x0000
#define OBJ_SIZE 0x40
#define MAX_ENEMIES 15

static const MmxDiffGame *s_game;

typedef struct Level {
  int x_num, x_den; /* dano no X */
  int e_num, e_den; /* dano nos inimigos */
  int x_kill;       /* o primeiro dano mata */
} Level;

static const Level k_levels[] = {
    {1, 3, 3, 1, 0}, /* very_easy */
    {1, 2, 2, 1, 0}, /* easy */
    {1, 1, 1, 1, 0}, /* normal */
    {2, 1, 1, 2, 0}, /* hard */
    {1, 1, 1, 2, 1}, /* nightmare */
};

const char *const mmx_diff_values[] = {"very_easy", "easy", "normal", "hard", "nightmare", NULL};
const char *const mmx_diff_labels[] = {"Muito fácil", "Fácil", "Normal", "Difícil", "Pesadelo Maverick", NULL};

static int s_level = MMX_DIFF_DEFAULT;
/* Resto das frações (1/2, 1/3), para o dano fraco não sumir nem ficar inteiro:
 * um do X e um por objeto. */
static int s_x_rest;
static int s_enemy_rest[MAX_ENEMIES + 1];

static int scale(int dmg, int num, int den, int *rest) {
  int total = dmg * num + *rest;
  *rest = total % den;
  return total / den;
}

static bool scripted_fight(const uint8_t *ram) { return s_game->scripted_fight && s_game->scripted_fight(ram); }

static bool on_x_damage(SnesHookCpu *c, void *u) {
  (void)c;
  (void)u;
  const Level *l = &k_levels[s_level];
  if (s_level == MMX_DIFF_DEFAULT) return false;
  uint8_t *ram = snes_frame_wram();
  if (scripted_fight(ram)) return false;
  int dmg = ram[RAM_DAMAGE];
  if (dmg <= 0) return false;
  int v = l->x_kill ? 0x7F : scale(dmg, l->x_num, l->x_den, &s_x_rest);
  ram[RAM_DAMAGE] = (uint8_t)(v > 0x7F ? 0x7F : v);
  return false;
}

static bool on_enemy_damage(SnesHookCpu *c, void *u) {
  (void)u;
  const Level *l = &k_levels[s_level];
  if (s_level == MMX_DIFF_DEFAULT || (l->e_num == 1 && l->e_den == 1)) return false;
  uint32_t table = ((uint32_t)snes_hook_db(c) << 16) | (uint16_t)(s_game->damage_table + snes_hook_y(c));
  int dmg = snes_hook_read8(c, table);
  if (dmg <= 0 || dmg >= 0x80) return false; /* 0: sem dano; bit 7: tratamento especial */
  unsigned obj = snes_hook_x(c);
  if (scripted_fight(snes_frame_wram())) return false;
  int slot = obj >= s_game->enemies ? (int)((obj - s_game->enemies) / OBJ_SIZE) : MAX_ENEMIES;
  if (slot >= s_game->enemy_count || slot > MAX_ENEMIES) slot = MAX_ENEMIES;
  int want = scale(dmg, l->e_num, l->e_den, &s_enemy_rest[slot]);
  int hp = snes_hook_a(c) & 0x7F;
  /* O SBC do jogo faz A - dmg: A passa a ser vida - want + dmg, para a conta
   * (e as flags que decidem a morte) sair com o dano novo. O dano novo não
   * passa da vida (zero já mata): a conta é de 8 bits, e com um dano grande
   * multiplicado (o carrinho com espinhos da fase do Armored Armadillo) o
   * resultado dava a volta, saía positivo e o inimigo não morria. */
  if (want > hp) want = hp;
  int a = hp - want + dmg;
  snes_hook_set_a8(c, (uint8_t)(a & 0xFF));
  return false;
}

void mmx_diff_init(const MmxDiffGame *game) {
  s_game = game;
  for (int i = 0; i < 2; i++) snes_hooks_add(game->hook_x_damage[i], on_x_damage, NULL);
  snes_hooks_add(game->hook_enemy_damage, on_enemy_damage, NULL);
}

void mmx_diff_set(const char *name) {
  s_level = MMX_DIFF_DEFAULT;
  for (int i = 0; mmx_diff_values[i]; i++)
    if (name && strcmp(name, mmx_diff_values[i]) == 0) s_level = i;
  s_x_rest = 0;
  memset(s_enemy_rest, 0, sizeof(s_enemy_rest));
}

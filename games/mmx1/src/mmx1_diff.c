/* Dificuldade do X1: ver mmx1_diff.h e docs/context/mmx1-dificuldade.md. */
#include "mmx1_diff.h"

#include <stdint.h>
#include <string.h>

#include "snes_frame.h"
#include "snes_hooks.h"

/* Dano no X: as duas rotinas põem o dano em $0000 (já cortado pela metade
 * com a armadura do corpo) e fazem vida ($0BCF & $7F) - $0000; zero ou menos
 * mata. O gancho fica no LDA $0BCF de cada uma. */
#define HOOK_X_DAMAGE_1 0x849D50
#define HOOK_X_DAMAGE_2 0x849F59
#define RAM_DAMAGE 0x0000
/* Dano nos inimigos: vida (+$27 do objeto, & $7F) - tabela $EF37,y (dano da
 * arma contra o inimigo); zero ou menos mata. O gancho fica no SBC, com A =
 * vida e X = objeto. */
#define HOOK_ENEMY_DAMAGE 0x849E73
#define DAMAGE_TABLE 0xEF37
#define OBJ_BASE 0x0E68
#define OBJ_SIZE 0x40
#define OBJ_COUNT 15
#define OBJ_ID 0x0A
/* Vile na armadura, nas lutas que o roteiro decide (fase de introdução):
 * 127 de vida e o X não pode vencer nem morrer. No original a vida do X vai
 * de 3 em 3 até 1 e o roteiro paralisa o X; com dano 2x ele morre e volta ao
 * checkpoint, e com os inimigos 3x a armadura é destruída antes da hora e a
 * cena para. Enquanto ele está vivo, o dano fica o original nos dois sentidos. */
#define OBJ_ID_VILE_ARMOR 50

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

const char *const mmx1_diff_values[] = {"very_easy", "easy", "normal", "hard", "nightmare", NULL};
const char *const mmx1_diff_labels[] = {"Muito fácil", "Fácil", "Normal", "Difícil", "Pesadelo Maverick", NULL};

static int s_level = MMX1_DIFF_DEFAULT;
/* Resto das frações (1/2, 1/3), para o dano fraco não sumir nem ficar inteiro:
 * um do X e um por objeto. */
static int s_x_rest;
static int s_enemy_rest[OBJ_COUNT + 1];

static int scale(int dmg, int num, int den, int *rest) {
  int total = dmg * num + *rest;
  *rest = total % den;
  return total / den;
}

static bool scripted_fight(const uint8_t *ram) {
  for (int i = 0; i < OBJ_COUNT; i++) {
    const uint8_t *o = ram + OBJ_BASE + i * OBJ_SIZE;
    if (o[0] && o[OBJ_ID] == OBJ_ID_VILE_ARMOR) return true;
  }
  return false;
}

static bool on_x_damage(SnesHookCpu *c, void *u) {
  (void)c;
  (void)u;
  const Level *l = &k_levels[s_level];
  if (s_level == MMX1_DIFF_DEFAULT) return false;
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
  if (s_level == MMX1_DIFF_DEFAULT || (l->e_num == 1 && l->e_den == 1)) return false;
  uint32_t table = ((uint32_t)snes_hook_db(c) << 16) | (uint16_t)(DAMAGE_TABLE + snes_hook_y(c));
  int dmg = snes_hook_read8(c, table);
  if (dmg <= 0 || dmg >= 0x80) return false; /* 0: sem dano; bit 7: tratamento especial */
  unsigned obj = snes_hook_x(c);
  if (scripted_fight(snes_frame_wram())) return false;
  int slot = obj >= OBJ_BASE && obj < OBJ_BASE + OBJ_COUNT * OBJ_SIZE ? (int)((obj - OBJ_BASE) / OBJ_SIZE) : OBJ_COUNT;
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

void mmx1_diff_init(void) {
  snes_hooks_add(HOOK_X_DAMAGE_1, on_x_damage, NULL);
  snes_hooks_add(HOOK_X_DAMAGE_2, on_x_damage, NULL);
  snes_hooks_add(HOOK_ENEMY_DAMAGE, on_enemy_damage, NULL);
}

void mmx1_diff_set(const char *name) {
  s_level = MMX1_DIFF_DEFAULT;
  for (int i = 0; mmx1_diff_values[i]; i++)
    if (name && strcmp(name, mmx1_diff_values[i]) == 0) s_level = i;
  s_x_rest = 0;
  memset(s_enemy_rest, 0, sizeof(s_enemy_rest));
}

/* Ver mmx5_diff.h. */
#include "mmx5_diff.h"

#include "mmx5_ram.h"
#include "xps_diff.h"

/* --- jogador ------------------------------------------------------------------- */

#define FN_PLAYER_DAMAGE 0x80031670u
#define FN_CONTACT 0x800317B8u

static PsxBlockFn s_damage, s_contact;

/* Dano no jogador (a0) com a dificuldade do jogo, a armadura e as peças: a1
 * entra e v0 sai. 0x7F mata; negativo é vírus, que fica como no original. */
static void on_player_damage(Psx *p) {
  if (xps_diff_original()) {
    xps_original(p, s_damage);
    return;
  }
  xps_call(p, FN_PLAYER_DAMAGE, s_damage, p->r[31]);
  const int32_t dmg = (int32_t)p->r[2];
  if (dmg > 0 && dmg < 0x7F) p->r[2] = xps_diff_kills() ? 0x7Fu : (uint32_t)xps_diff_player(dmg);
}

/* Encostou em algo que machuca (a0: inimigo ou tiro, dano em +0x60). Montado, o
 * dano sai direto da vida do veículo, sem passar pela rotina de cima, e zerar
 * a vida já põe a morte em andamento: a vida é acertada antes, para sobrar o
 * que deve. */
static void on_contact(Psx *p) {
  const int8_t ride = xps_s8(p, X5_PLAYER + X5_PLAYER_RIDE);
  const uint32_t at = (ride == X5_RIDE_ARMOR ? X5_ARMOR : X5_BIKE) + 0x5Cu;
  const int dmg = xps_s8(p, p->r[4] + 0x60), hp = xps_s8(p, at);
  if (xps_diff_original() || ride >= 0 || dmg <= 0 || dmg == 0x7F || hp <= 0) {
    xps_original(p, s_contact);
    return;
  }
  /* A armadura de combate não morre com o jogador no Pesadelo. */
  const int want = xps_diff_kills() && ride != X5_RIDE_ARMOR ? 0x7F : xps_diff_player(dmg);
  const int left = hp > want ? hp - want : 0, set = left + dmg > 0x7F ? 0x7F : left + dmg;
  psx_wr8(p, at, (uint32_t)set, 0);
  xps_call(p, FN_CONTACT, s_contact, p->r[31]);
  if (xps_u8(p, at) != set) return;
  psx_wr8(p, at, (uint32_t)hp, 0); /* não encostou */
  xps_diff_player_undo();
}

/* --- inimigos -------------------------------------------------------------------- */

/* No fácil do jogo o dano do jogador sobe um quarto. O mod troca a linha da
 * tabela em um dos golpes. */
static int enemy_damage(const Psx *p, uint32_t table, uint32_t shot) {
  int dmg = xps_diff_table(p, table, shot);
  if (xps_u32(p, 0x80031FA4u) == 0x0C07EB6Cu /* jal 0x801FADB0 */ && xps_u8(p, shot + 1) == 0x1A && xps_u8(p, shot + 0x17) == 0x87)
    dmg = xps_s8(p, table + 0x33);
  if (dmg > 0 && !xps_u8(p, X5_ENGINE + X5_GAME_LEVEL)) dmg += dmg / 4;
  return dmg > 0x7F ? 0x7F : dmg;
}

static const XpsDiffEnemies k_enemies = {X5_MAIN_OBJECTS, X5_MAIN_COUNT, X5_MAIN_SIZE, 0x80031F60u, enemy_damage};

void mmx5_diff_install(PsxBlockFn *table) {
  xps_hook(table, FN_PLAYER_DAMAGE, on_player_damage, &s_damage);
  xps_hook(table, FN_CONTACT, on_contact, &s_contact);
  xps_diff_install(table, &k_enemies);
}

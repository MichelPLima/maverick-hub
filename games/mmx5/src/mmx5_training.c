/* Ver mmx5_training.h. */
#include "mmx5_training.h"

#include <string.h>

#include "mmx5_ram.h"
#include "mmx5_start.h"
#include "xps_wheel.h"

static const char *const k_bosses[] = {"Grizzly Slash", "Dark Dizzy", "Duff McWhalen", "Mattrex", "Squid Adler",
                                       "Izzy Glow",     "Axle the Red", "The Skiver",  NULL};
static const char *const k_characters[] = {"X", "Zero", NULL};
/* As do Zero mudam com o mod Tweaks: ele escolhe na luta. */
static const char *const k_weapons[] = {"X-Buster",    "Crescent Shot", "Dark Hold",  "Goo Shaver", "Ground Fire",
                                        "Tri-Thunder", "F-Laser",       "Spike Ball", "Wing Spiral", NULL};
static const char *const k_gear_zero[] = {"Corações", "Só o Zero", NULL};

#define STAGE_REMATCH 12
#define FIRST_ROOM 2 /* ponto de retorno da primeira sala, na ordem das fases */
#define FULL_TIME (16u * 60 * 60 * 60) /* as 16 horas do começo, em quadros */

static void arm(const TrainingChoice *c) {
  uint8_t block[MMX5_BLOCK] = {0};
  block[MMX5_B_LEVEL] = 1;
  block[MMX5_B_MAX_HP] = block[MMX5_B_MAX_HP + 1] = c->full ? 0x30 : 0x20;
  block[MMX5_B_MAX_WEAPON] = block[MMX5_B_MAX_WEAPON + 1] = 0x30;
  block[MMX5_B_BOSSES] = c->full ? 0xFF : 0;
  block[MMX5_B_RANK] = 5; /* as de um jogo novo */
  block[MMX5_B_RANK + 1] = 3;
  for (int i = 0; i < 4; i++) block[MMX5_B_TIME + i] = (uint8_t)(FULL_TIME >> (8 * i));
  memset(&block[MMX5_B_SCENES], 0xFF, 32);
  const Mmx5Place place = {.stage = STAGE_REMATCH,
                           .checkpoint = (uint8_t)(FIRST_ROOM + c->boss),
                           .character = (uint8_t)c->character,
                           .armor = c->full && !c->character};
  mmx5_start(block, &place);
}

static uint16_t drive(Psx *p) { return mmx5_start_busy() ? mmx5_start_drive(p) : 0; }

static PsxFight fight(const Psx *p) {
  PsxFight f = {0};
  const uint32_t boss = xps_u32(p, X5_ENGINE + 0x20);
  f.boss_hp = boss ? xps_u8(p, boss + 0x5C) & 0x7F : 0;
  /* A barra fica vazia enquanto o chefe se apresenta, até nove segundos: a
   * luta é guardada quando ela começa a encher. */
  f.bar = xps_u8(p, X5_ENGINE) == X5_PLAYING && xps_u8(p, X5_ENGINE + XPS_BOSS_ON) == 1 && f.boss_hp;
  /* Em algumas salas o jogador já anda enquanto a barra do chefe enche. */
  f.begun = !xps_u8(p, X5_ENGINE + 0x1C) && f.boss_hp >= xps_u8(p, X5_BOSS_MAX_HP);
  f.hp = xps_u8(p, X5_PLAYER + 0x5C) & 0x7F;
  return f;
}

static void refill(Psx *p) {
  psx_wr8(p, X5_PLAYER + 0x5C, xps_u8(p, X5_ENGINE + 0x47 + (xps_u8(p, X5_CHARACTER) != 0)), 0);
  psx_wr8(p, X5_PLAYER + 0xC9, 0xFF, 0); /* todas as armas, ou as técnicas do Zero */
  for (uint32_t i = 0; i < 9; i++) psx_wr16(p, X5_PLAYER + 0xA8 + i * 2, xps_u16(p, X5_PLAYER + 0x148), 0);
}

static bool hold_weapon(const Psx *p, int weapon) {
  if (xps_u8(p, X5_CHARACTER) || xps_u8(p, X5_PLAYER + 0x93) == weapon) return true;
  xps_wheel_request(p, weapon);
  return false;
}

/* Nível e vida do chefe: a0 negativo é o nível máximo, o da revanche; 1, o
 * calculado pelo tempo que falta e pelas armas que o jogador tem. */
#define FN_BOSS_LEVEL 0x80024548u
static PsxBlockFn s_boss_level;
static void boss_level(Psx *p) {
  if (psx_training_active() && !psx_training_choice()->full) p->r[4] = 1;
  xps_original(p, s_boss_level);
}
void mmx5_training_install(PsxBlockFn *table) { xps_hook(table, FN_BOSS_LEVEL, boss_level, &s_boss_level); }

const PsxTraining g_mmx5_training = {
    .info = {.id = "mmx5",
             .frame_rate = (double)PSX_CPU_HZ / PSX_FRAME_CYCLES,
             .bosses = k_bosses,
             .characters = k_characters,
             .weapons = {k_weapons, NULL},
             .gear_labels = {NULL, k_gear_zero}},
    .arm = arm,
    .drive = drive,
    .fight = fight,
    .refill = refill,
    .hold_weapon = hold_weapon,
};

/* Ver mmx4_training.h. */
#include "mmx4_training.h"

#include "mmx4_ram.h"
#include "mmx4_start.h"
#include "mmx4_wheel.h"

const char *const mmx4_bosses[9] = {"Web Spider",   "Frost Walrus",  "Split Mushroom", "Magma Dragoon", "Jet Stingray",
                                    "Cyber Peacock", "Storm Owl",     "Slash Beast",    NULL};
static const char *const k_characters[] = {"X", "Zero", NULL};
static const char *const k_weapons[] = {"X-Buster",     "Lightning Web", "Frost Tower",    "Soul Body", "Rising Fire",
                                        "Ground Hunter", "Aiming Laser", "Double Cyclone", "Twin Slasher", NULL};
static const char *const k_gear_zero[] = {"Corações", "Só o Zero", NULL};

/* O último ponto de retorno do segundo trecho de cada fase, antes do chefe. */
static const uint8_t k_checkpoint[8] = {5, 3, 3, 3, 1, 1, 3, 3};
#define STAGE_AIR_FORCE 7 /* o único em que se anda para a esquerda */

static int s_stage, s_frames;

static void arm(const TrainingChoice *c) {
  s_stage = c->boss + 1;
  s_frames = 0;
  /* Os outros chefes contam como vencidos; as armas entram na luta. */
  Mmx4Progress g = {.character = (uint8_t)c->character,
                    .max_hp = c->full ? 0x30 : 0x20,
                    .bosses = (uint8_t)~(1u << c->boss),
                    .story = 3,
                    .upgrades = c->full ? 0x00FF : 0};
  if (c->full && !c->character) {
    g.armor = 0x0F;
    g.arm = 2; /* tiro de plasma */
  }
  mmx4_start(&g, s_stage, 1, k_checkpoint[c->boss]);
}

static uint16_t drive(Psx *p) {
  if (mmx4_start_busy()) return mmx4_start_drive(p);
  /* Anda até a porta. O botão de pulo sobe as paredes e os degraus e passa os
   * diálogos. */
  uint16_t b = 1u << (s_stage == STAGE_AIR_FORCE ? PSX_LEFT : PSX_RIGHT);
  if (++s_frames % 24 < 12) b |= 1u << PSX_CROSS;
  return b;
}

static PsxFight fight(const Psx *p) {
  PsxFight f = {0};
  uint32_t boss = x4_u32(p, X4_ENGINE + 0x20);
  f.bar = x4_u8(p, X4_ENGINE) == 6 && x4_u8(p, X4_BOSS_ON) == 1 && boss;
  f.begun = !x4_u8(p, X4_ENGINE + 0x1C);
  f.boss_hp = boss ? x4_u8(p, boss + 0x5C) & 0x7F : 0;
  f.hp = x4_u8(p, X4_PLAYER + 0x5C) & 0x7F;
  return f;
}

static void refill(Psx *p) {
  psx_wr8(p, X4_PLAYER + 0x5C, x4_u8(p, X4_ENGINE + 0x46), 0);
  psx_wr8(p, X4_PLAYER + 0xB9, 0xFF, 0); /* todas as armas, ou as técnicas do Zero */
  for (uint32_t i = 0; i < 9; i++) psx_wr8(p, X4_PLAYER + 0xA8 + i, 0x30, 0);
}

static bool hold_weapon(const Psx *p, int weapon) {
  if (x4_u8(p, X4_CHARACTER) || x4_u8(p, X4_PLAYER + 0x93) == weapon) return true;
  mmx4_wheel_request(p, weapon);
  return false;
}

const PsxTraining g_mmx4_training = {
    .info = {.id = "mmx4",
             .frame_rate = (double)PSX_CPU_HZ / PSX_FRAME_CYCLES,
             .bosses = mmx4_bosses,
             .characters = k_characters,
             .weapons = {k_weapons, NULL},
             .gear_labels = {NULL, k_gear_zero}},
    .arm = arm,
    .drive = drive,
    .fight = fight,
    .refill = refill,
    .hold_weapon = hold_weapon,
};

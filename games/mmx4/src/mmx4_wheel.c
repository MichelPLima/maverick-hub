/* Ver mmx4_wheel.h. */
#include "mmx4_wheel.h"

#include "mmx4_ram.h"

#define PENDING_FRAMES 60 /* quanto um pedido espera o jogo deixar trocar */
#define NONE (-1)
#define TANKS (X4_ENGINE + 0x5Cu) /* dois de vida (bit 7: tem) e o das armas */
#define TANK_FULL 0x20
#define WEAPON_FULL 0x30
#define WEAPONS (X4_PLAYER + 0xA8u) /* energia: 0 = Giga Attack, 1 a 8 */
#define OWNED_WEAPONS (X4_PLAYER + 0xB9u)
#define SOUND_REFILL 0x17u

static struct {
  int weapon, left;     /* arma pedida e quadros que ela ainda espera */
  int tank;             /* tanque em uso: 0, 1, 2 (o das armas) ou NONE */
  uint32_t last_frame;
} S = {NONE, 0, NONE, 0};

static int hp(const Psx *p) { return x4_u8(p, X4_PLAYER + 0x5C) & 0x7F; }
static int max_hp(const Psx *p) { return x4_u8(p, X4_ENGINE + 0x46); }
static int tank_energy(const Psx *p, int i) { return x4_u8(p, TANKS + (uint32_t)i) & 0x7F; }
static bool has_tank(const Psx *p, int i) {
  return i < 2 ? x4_u8(p, TANKS + (uint32_t)i) & 0x80 : (x4_u16(p, X4_ENGINE + 0x5A) & 0x4000) != 0;
}
/* O jogo gasta o primeiro antes e passa o segundo para o lugar dele. */
static int life_tank(const Psx *p) {
  if (has_tank(p, 0) && tank_energy(p, 0)) return 0;
  if (has_tank(p, 1) && tank_energy(p, 1)) return 1;
  return NONE;
}

bool mmx4_wheel_ready(const Psx *p) {
  return x4_u8(p, X4_ENGINE) == 6 && x4_u8(p, X4_ENGINE + 1) == 0 && !x4_u8(p, X4_ENGINE + 0x1C) &&
         x4_u8(p, X4_ENGINE + 0x1F) && !x4_u8(p, X4_PLAYER + 0xC3) && hp(p) > 0;
}

bool mmx4_wheel_owned(const Psx *p, int slot) {
  if (slot == MMX4_WHEEL_TANK) return has_tank(p, 0) || has_tank(p, 1);
  if (slot == MMX4_WHEEL_WTANK) return has_tank(p, 2);
  if (x4_u8(p, X4_CHARACTER)) return false; /* o Zero luta sempre com o sabre */
  return slot == MMX4_WHEEL_BUSTER || (slot >= 1 && slot <= 8 && (x4_u8(p, OWNED_WEAPONS) >> (slot - 1) & 1));
}

static bool weapons_full(const Psx *p) {
  for (uint32_t i = 0; i < 9; i++)
    if (x4_u8(p, WEAPONS + i) < WEAPON_FULL) return false;
  return true;
}

bool mmx4_wheel_useful(const Psx *p, int slot) {
  if (slot == MMX4_WHEEL_TANK) return life_tank(p) != NONE && hp(p) < max_hp(p);
  if (slot == MMX4_WHEEL_WTANK) return tank_energy(p, 2) && !weapons_full(p);
  return slot == MMX4_WHEEL_BUSTER || x4_u8(p, WEAPONS + (uint32_t)slot) > 0;
}

float mmx4_wheel_energy(const Psx *p, int slot) {
  if (slot == MMX4_WHEEL_TANK) return (float)(tank_energy(p, 0) + tank_energy(p, 1)) / (2 * TANK_FULL);
  if (slot == MMX4_WHEEL_WTANK) return (float)tank_energy(p, 2) / TANK_FULL;
  return (float)x4_u8(p, WEAPONS + (uint32_t)slot) / WEAPON_FULL;
}

void mmx4_wheel_request(const Psx *p, int slot) {
  if (!mmx4_wheel_ready(p) || !mmx4_wheel_owned(p, slot)) return;
  if (slot == MMX4_WHEEL_TANK || slot == MMX4_WHEEL_WTANK) {
    if (S.tank == NONE && mmx4_wheel_useful(p, slot)) S.tank = slot == MMX4_WHEEL_TANK ? life_tank(p) : 2;
    return;
  }
  S.weapon = slot;
  S.left = PENDING_FRAMES;
}

void mmx4_wheel_reset(void) {
  S.weapon = NONE;
  S.tank = NONE;
}

/* --- troca pelo código do jogo ------------------------------------------------- */

#define FN_SELECT 0x80036F50u /* a0: jogador; lê os botões de troca */
#define FN_WEAPONS 0x80021340u /* uma vez por quadro de jogo, sem a pausa */
#define FN_SOUND 0x8001540Cu

static PsxBlockFn s_select, s_weapons, s_sound;

static void on_select(Psx *p) {
  const uint32_t who = p->r[4];
  if (S.weapon == NONE || who != X4_PLAYER) {
    x4_original(p, s_select);
    return;
  }
  const uint32_t owned = x4_u8(p, OWNED_WEAPONS), held = x4_u16(p, who + 0x7C), pressed = x4_u16(p, who + 0x80);
  if (x4_u8(p, who + 0x93) == S.weapon || --S.left < 0) {
    S.weapon = NONE;
    x4_original(p, s_select);
    return;
  }
  psx_wr8(p, OWNED_WEAPONS, S.weapon ? 1u << (S.weapon - 1) : 0, 0);
  psx_wr16(p, who + 0x7C, held & ~0x600u, 0);
  psx_wr16(p, who + 0x80, 0x200, 0); /* próxima arma */
  x4_call(p, FN_SELECT, s_select, p->r[31]);
  psx_wr8(p, OWNED_WEAPONS, owned, 0);
  psx_wr16(p, who + 0x7C, held, 0);
  psx_wr16(p, who + 0x80, pressed, 0);
}

/* --- tanques ----------------------------------------------------------------------- */

/* Como na pausa: uma unidade a cada dois quadros, até o tanque acabar. */
static bool tank_step(Psx *p) {
  int energy = tank_energy(p, S.tank);
  if (!energy || !hp(p)) {
    if (S.tank == 0 && has_tank(p, 1)) { /* o segundo passa para o lugar do primeiro */
      psx_wr8(p, TANKS, x4_u8(p, TANKS + 1), 0);
      psx_wr8(p, TANKS + 1, 0x80, 0);
    }
    S.tank = NONE;
    return false;
  }
  if (S.tank == 2) {
    if (weapons_full(p)) { /* o que sobra fica, como na pausa */
      S.tank = NONE;
      return false;
    }
    for (uint32_t i = 0; i < 9; i++) {
      uint8_t v = x4_u8(p, WEAPONS + i);
      if (v < WEAPON_FULL) psx_wr8(p, WEAPONS + i, v + 1u, 0);
    }
    psx_wr8(p, TANKS + 2, (uint32_t)energy - 1u, 0);
    return true;
  }
  psx_wr8(p, TANKS + (uint32_t)S.tank, (uint32_t)(energy - 1) | 0x80u, 0);
  int v = hp(p) < max_hp(p) ? hp(p) + 1 : max_hp(p);
  psx_wr8(p, X4_PLAYER + 0x5C, (uint32_t)v | (x4_u8(p, X4_PLAYER + 0x5C) & 0x80u), 0);
  return true;
}

static void on_weapons(Psx *p) {
  uint32_t frame = x4_u32(p, X4_FRAME_COUNTER);
  if (S.tank != NONE && frame != S.last_frame && !(frame & 1) && tank_step(p) && !(frame & 3)) {
    const uint32_t a[4] = {p->r[4], p->r[5], p->r[6], p->r[7]}, ra = p->r[31];
    p->r[4] = 0;
    p->r[5] = SOUND_REFILL;
    p->r[6] = 0;
    x4_call(p, FN_SOUND, s_sound, ra);
    for (int i = 0; i < 4; i++) p->r[4 + i] = a[i];
    p->pc = FN_WEAPONS;
  }
  S.last_frame = frame;
  x4_original(p, s_weapons);
}

void mmx4_wheel_install(PsxBlockFn *table) {
  x4_hook(table, FN_SELECT, on_select, &s_select);
  x4_hook(table, FN_WEAPONS, on_weapons, &s_weapons);
  s_sound = table[(FN_SOUND & 0x1FFFFFu) >> 2];
}

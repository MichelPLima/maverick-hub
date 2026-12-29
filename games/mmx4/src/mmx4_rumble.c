/* Ver mmx4_rumble.h. */
#include "mmx4_rumble.h"

#include <stdio.h>
#include <stdlib.h>

#include "input/input.h"
#include "mmx4_ram.h"

#define VISUAL_BLAST 4 /* a explosão de inimigos, chefes e cenário */
/* Tiros do X (tipo do objeto). */
#define SHOT_HALF 9
#define SHOT_FULL 18
#define SHOT_STOCK 19
#define SHOT_PLASMA 20
#define SHOT_NOVA 22 /* Nova Strike */

static bool s_on, s_valid;
static int s_hp, s_ride_hp;
static uint8_t s_shots[X4_WEAPON_COUNT], s_blasts[X4_VISUAL_COUNT]; /* tipo + 1 dos vivos */
static int s_quiet; /* quadros até aceitar outra explosão */

void mmx4_rumble_reset(void) {
  s_valid = false;
  s_quiet = 0;
}

void mmx4_rumble_set_enabled(bool on) {
  s_on = on;
  mmx4_rumble_reset();
}

static void pulse(const char *what, float low, float high, int ms) {
  static int trace = -1;
  if (trace < 0) trace = getenv("MMX_RUMBLE_TRACE") != NULL;
  if (trace) fprintf(stderr, "vibração: %s (%.2f, %.2f, %d ms)\n", what, (double)low, (double)high, ms);
  hub_input_rumble(low, high, ms);
}

/* O tipo (+ 1) do objeto na vaga; true se nasceu agora. */
static bool born(const Psx *p, uint32_t at, uint8_t *last) {
  uint8_t now = x4_u8(p, at) ? (uint8_t)(x4_u8(p, at + 1) + 1) : 0;
  bool is_new = now && now != *last;
  *last = now;
  return is_new;
}

void mmx4_rumble_after_frame(const Psx *p) {
  if (!s_on) return;
  if (x4_u8(p, X4_ENGINE) != 6) {
    mmx4_rumble_reset();
    return;
  }
  int hp = x4_u8(p, X4_PLAYER + 0x5C) & 0x7F;
  bool riding = x4_u8(p, X4_PLAYER + 0xC5) & 0x80;
  int ride_hp = riding ? x4_u8(p, X4_RIDE + 0x5C) & 0x7F : 0;
  int shot = 0;
  bool blast = false;
  for (uint32_t i = 0; i < X4_WEAPON_COUNT; i++)
    if (born(p, X4_WEAPON_OBJECTS + i * X4_WEAPON_SIZE, &s_shots[i]) && s_shots[i] - 1 >= SHOT_HALF) shot = s_shots[i] - 1;
  for (uint32_t i = 0; i < X4_VISUAL_COUNT; i++)
    if (born(p, X4_VISUAL_OBJECTS + i * X4_VISUAL_SIZE, &s_blasts[i]) && s_blasts[i] == VISUAL_BLAST + 1) blast = true;

  if (s_valid) {
    if (s_quiet) s_quiet--;
    if (hp < s_hp) {
      if (!hp) pulse("morte", 1.0f, 1.0f, 600);
      else pulse("dano", 0.8f, 0.5f, 200);
      s_quiet = 10; /* o estouro do dano não vibra por cima */
    } else if (ride_hp < s_ride_hp && riding) {
      pulse("dano no veículo", 0.6f, 0.4f, 160);
      s_quiet = 10;
    }
    if (shot == SHOT_HALF) pulse("tiro meio carregado", 0.2f, 0.5f, 110);
    else if (shot >= SHOT_FULL && shot <= SHOT_PLASMA) pulse("tiro carregado", 0.5f, 0.8f, 180);
    else if (shot == SHOT_NOVA) pulse("Nova Strike", 0.9f, 0.9f, 350);
    else if (shot > SHOT_HALF && shot < SHOT_FULL) pulse("arma carregada", 0.5f, 0.7f, 180);
    if (blast && !s_quiet) {
      pulse("explosão", 0.45f, 0.25f, 130);
      s_quiet = 8;
    }
  }
  s_hp = hp;
  s_ride_hp = ride_hp;
  s_valid = true;
}

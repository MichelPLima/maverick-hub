/* Vibração do controle: ver mmx_rumble.h. */
#include "mmx_rumble.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "input/input.h"
#include "mmx_sprites.h"
#include "snes_frame.h"

#define FX_SIZE 0x20
#define FX_MAX 64
#define SHOT_SIZE 0x40
#define CHARGE_MIN 20  /* quadros de faísca: menos que isso é um toque no botão */
#define CHARGE_FULL 90
#define SHOT_WAIT 4    /* quadros entre as faíscas sumirem e o tiro nascer */

static const MmxRumbleGame *s_game;
static bool s_on;
static bool s_valid;       /* s_hp e os vivos são do quadro anterior */
static int s_hp;
static uint8_t s_fx[FX_MAX]; /* tipo + 1 dos efeitos vivos no quadro anterior */
static int s_charge;       /* quadros de carga */
static int s_released, s_released_charge; /* quadros até desistir de esperar o tiro */
static uint32_t s_shots;   /* tiros vivos no quadro anterior */
static int s_quiet;        /* quadros até aceitar outra explosão */

void mmx_rumble_init(const MmxRumbleGame *game) {
  s_game = game;
  mmx_rumble_reset();
}

void mmx_rumble_set_enabled(bool on) {
  s_on = on;
  mmx_rumble_reset();
}

void mmx_rumble_reset(void) {
  s_valid = false;
  s_charge = s_released = s_quiet = 0;
}

static void pulse(const char *what, float low, float high, int ms) {
  static int trace = -1;
  if (trace < 0) trace = getenv("MMX_RUMBLE_TRACE") != NULL;
  if (trace) fprintf(stderr, "vibração: %s (%.2f, %.2f, %d ms)\n", what, (double)low, (double)high, ms);
  hub_input_rumble(low, high, ms);
}

void mmx_rumble_after_frame(void) {
  const uint8_t *r = snes_frame_wram();
  if (!s_on || !s_game || !r) return;
  const MmxGlowGame *g = s_game->objects;
  if (!s_game->playing(r)) {
    mmx_rumble_reset();
    return;
  }
  int hp = r[s_game->hp] & 0x7F;
  uint32_t shots = 0;
  for (int i = 0, o = g->shot_first; o < g->shot_end && i < 32; i++, o += SHOT_SIZE)
    if (r[o + MMX_OBJ_ALIVE]) shots |= 1u << i;
  int n = (s_game->fx_end - s_game->fx_first) / FX_SIZE;
  if (n > FX_MAX) n = FX_MAX;
  bool boom = false;
  for (int i = 0; i < n; i++) {
    int o = s_game->fx_first + i * FX_SIZE;
    uint8_t t = r[o + MMX_OBJ_ALIVE] ? (uint8_t)(r[o + MMX_OBJ_TYPE] + 1) : 0;
    if (t == s_game->explosion + 1 && s_fx[i] != t) boom = true;
    s_fx[i] = t;
  }
  bool charging = r[g->charge + MMX_OBJ_ALIVE] != 0;
  if (!s_valid) {
    s_valid = true;
    s_hp = hp;
    s_shots = shots;
    return;
  }

  if (s_quiet) s_quiet--;
  if (hp < s_hp) {
    if (!hp) pulse("morte", 1.0f, 1.0f, 600);
    else pulse("dano", 0.8f, 0.5f, 200);
    s_quiet = 10; /* o estouro do dano não vibra por cima */
  }
  s_hp = hp;

  if (charging) {
    s_charge++;
  } else if (s_charge) {
    s_released = s_charge >= CHARGE_MIN ? SHOT_WAIT : 0;
    s_released_charge = s_charge;
    s_charge = 0;
  }
  if (s_released) {
    s_released--;
    if (shots & ~s_shots) {
      s_released = 0;
      if (s_released_charge >= CHARGE_FULL) pulse("tiro carregado", 0.5f, 0.8f, 180);
      else pulse("tiro meio carregado", 0.2f, 0.5f, 110);
    }
  }
  s_shots = shots;

  if (boom && !s_quiet) {
    pulse("explosão", 0.45f, 0.25f, 130);
    s_quiet = 8;
  }
}

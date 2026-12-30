/* Ver xps_rumble.h. */
#include "xps_rumble.h"

#include <stdio.h>
#include <stdlib.h>

#include "input/input.h"
#include "xps.h"

#define WEAPONS_MAX 32
#define VISUALS_MAX 96

static const XpsRumbleGame *G;
static bool s_on, s_valid, s_giga;
static int s_hp, s_ride_hp;
static uint8_t s_shots[WEAPONS_MAX], s_blasts[VISUALS_MAX]; /* tipo + 1 dos vivos */
static int s_quiet; /* quadros até aceitar outra explosão */

void xps_rumble_game(const XpsRumbleGame *game) { G = game; }

void xps_rumble_reset(void) {
  s_valid = false;
  s_quiet = 0;
}

void xps_rumble_set_enabled(bool on) {
  s_on = on;
  xps_rumble_reset();
}

static void pulse(const char *what, float low, float high, int ms) {
  static int trace = -1;
  if (trace < 0) trace = getenv("MMX_RUMBLE_TRACE") != NULL;
  if (trace) fprintf(stderr, "vibração: %s (%.2f, %.2f, %d ms)\n", what, (double)low, (double)high, ms);
  hub_input_rumble(low, high, ms);
}

/* O tipo (+ 1) do objeto na vaga; true se nasceu agora. */
static bool born(const Psx *p, uint32_t at, uint8_t *last) {
  uint8_t now = xps_u8(p, at) ? (uint8_t)(xps_u8(p, at + 1) + 1) : 0;
  bool is_new = now && now != *last;
  *last = now;
  return is_new;
}

void xps_rumble_after_frame(const Psx *p) {
  if (!s_on) return;
  if (xps_u8(p, G->engine) != G->playing) {
    xps_rumble_reset();
    return;
  }
  int hp = xps_u8(p, G->player + 0x5C) & 0x7F, ride_hp = G->ride_hp(p);
  XpsRumbleShot shot = XPS_SHOT_PLAIN;
  bool blast = false, giga = G->giga && G->giga(p);
  for (uint32_t i = 0; i < G->weapon_count && i < WEAPONS_MAX; i++)
    if (born(p, G->weapons + i * G->weapon_size, &s_shots[i])) {
      XpsRumbleShot now = G->shot(s_shots[i] - 1);
      if (now != XPS_SHOT_PLAIN) shot = now;
    }
  for (uint32_t i = 0; i < G->visual_count && i < VISUALS_MAX; i++)
    if (born(p, G->visuals + i * G->visual_size, &s_blasts[i]) && s_blasts[i] == G->blast + 1) blast = true;

  if (s_valid) {
    if (s_quiet) s_quiet--;
    if (hp < s_hp) {
      if (!hp) pulse("morte", 1.0f, 1.0f, 600);
      else pulse("dano", 0.8f, 0.5f, 200);
      s_quiet = 10; /* o estouro do dano não vibra por cima */
    } else if (ride_hp >= 0 && ride_hp < s_ride_hp) {
      pulse("dano no veículo", 0.6f, 0.4f, 160);
      s_quiet = 10;
    }
    if (shot == XPS_SHOT_GIGA || (giga && !s_giga)) pulse("Giga Attack", 0.9f, 0.9f, 350);
    else if (shot == XPS_SHOT_HALF) pulse("tiro meio carregado", 0.2f, 0.5f, 110);
    else if (shot == XPS_SHOT_FULL) pulse("tiro carregado", 0.5f, 0.8f, 180);
    else if (shot == XPS_SHOT_WEAPON) pulse("arma carregada", 0.5f, 0.7f, 180);
    if (blast && !s_quiet) {
      pulse("explosão", 0.45f, 0.25f, 130);
      s_quiet = 8;
    }
  }
  s_hp = hp;
  s_ride_hp = ride_hp;
  s_giga = giga;
  s_valid = true;
}

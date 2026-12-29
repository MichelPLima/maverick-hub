/* Treino de chefes: ver psx_training.h. */
#include "psx_training.h"

#include <stdio.h>
#include <string.h>

#define PREPARE_FRAMES 2700 /* mais ou menos quanto leva, para a barra */
#define PREPARE_LIMIT 6000
#define WON_WAIT 300  /* a explosão do chefe */
#define LOST_WAIT 110 /* a do jogador */

typedef enum { IDLE, PREPARE, FILL, FIGHT, WON, LOST, OVER } Step;

static struct {
  const PsxTraining *game;
  Step step;
  TrainingChoice now;
  int frames; /* desde que a preparação começou, ou da luta */
  int wait;
  bool bar; /* a barra estava lá no quadro anterior */
  bool weapon_done;
  int attempt;
} T;
static TrainingChoice s_marked; /* de quem é o estado guardado */
static bool s_has_mark;

bool psx_training_ready(const TrainingChoice *c) {
  return s_has_mark && s_marked.boss == c->boss && s_marked.character == c->character && s_marked.full == c->full;
}

void psx_training_prepare(const PsxTraining *t, const TrainingChoice *c) {
  memset(&T, 0, sizeof(T));
  T.game = t;
  T.now = *c;
  T.step = PREPARE;
  s_has_mark = false;
}

void psx_training_fight(const PsxTraining *t, const TrainingChoice *c) {
  int attempt = T.game == t && T.step != IDLE && T.step != PREPARE ? T.attempt : 0;
  memset(&T, 0, sizeof(T));
  T.game = t;
  T.now = *c;
  T.step = FILL;
  T.attempt = attempt + 1;
}

void psx_training_stop(void) { T.step = IDLE; }
void psx_training_forget(void) {
  T.step = IDLE;
  s_has_mark = false;
}

bool psx_training_active(void) { return T.step != IDLE; }
bool psx_training_busy(void) { return T.step == PREPARE; }
const TrainingChoice *psx_training_choice(void) { return &T.now; }
int psx_training_frames(void) { return T.step >= FIGHT ? T.frames : 0; }
int psx_training_attempt(void) { return T.attempt; }

float psx_training_progress(void) {
  float p = (float)T.frames / PREPARE_FRAMES;
  return p > 1.0f ? 1.0f : p;
}

uint16_t psx_training_buttons(Psx *p, uint16_t player) { return T.step == PREPARE ? T.game->drive(p) : player; }

void psx_training_rewound(int frames) {
  if (T.step == WON || T.step == LOST) { /* o relógio só volta do golpe final para trás */
    int since = (T.step == WON ? WON_WAIT : LOST_WAIT) - T.wait;
    if (frames < since) {
      T.wait += frames;
      return;
    }
    frames -= since;
    T.step = FIGHT;
  }
  if (T.step != FIGHT) return;
  T.frames -= frames;
  if (T.frames > 0) return;
  T.frames = 0; /* antes do começo: a barra do chefe enche de novo */
  T.weapon_done = false;
  T.step = FILL;
}

PsxTrainingEvent psx_training_after_frame(Psx *p) {
  if (T.step == IDLE) return PSX_TRAINING_NONE;
  const PsxFight f = T.game->fight(p);
  switch (T.step) {
  case PREPARE: {
    T.frames++;
    bool appeared = f.bar && !T.bar;
    T.bar = f.bar;
    if (appeared) { /* num diálogo a barra some e volta: vale a última */
      s_marked = T.now;
      return PSX_TRAINING_MARK;
    }
    if (f.bar && f.begun) {
      s_has_mark = true;
      return PSX_TRAINING_READY;
    }
    if (T.frames <= PREPARE_LIMIT) return PSX_TRAINING_NONE;
    fprintf(stderr, "treino: não chegou ao chefe %d\n", T.now.boss + 1);
    T.step = IDLE;
    return PSX_TRAINING_FAILED;
  }
  case FILL: /* a barra enchendo: o jogador espera */
    if (!f.bar || !f.begun) return PSX_TRAINING_NONE;
    T.step = FIGHT;
    T.frames = 0;
    T.game->refill(p);
    return PSX_TRAINING_NONE;
  case FIGHT:
    T.frames++;
    if (!T.weapon_done) T.weapon_done = T.game->hold_weapon(p, T.now.weapon);
    if (f.hp <= 0) {
      T.step = LOST;
      T.wait = LOST_WAIT;
    } else if (!f.bar || f.boss_hp <= 0) {
      T.step = WON;
      T.wait = WON_WAIT;
    }
    return PSX_TRAINING_NONE;
  case WON:
  case LOST: { /* o relógio parou no golpe final */
    if (--T.wait > 0) return PSX_TRAINING_NONE;
    bool won = T.step == WON;
    T.step = OVER;
    return won ? PSX_TRAINING_WON : PSX_TRAINING_LOST;
  }
  default: return PSX_TRAINING_NONE; /* o resultado está na tela */
  }
}

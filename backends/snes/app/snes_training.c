/* Treino de chefes: ver snes_training.h. */
#include "snes_training.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "input/input.h"
#include "snes_frame.h"
#include "snes_rewind.h"
#include "util/fs.h"

#define OBJ_HP 0x27
#define PREPARE_FRAMES 1700 /* mais ou menos quanto leva, para a barra */
#define PREPARE_LIMIT 3600
#define FILL_STILL 10       /* quadros com a vida do chefe parada: a barra encheu */
#define WON_WAIT 340        /* a explosão do chefe, até o clarão passar */
#define LOST_WAIT 110       /* a do X */

typedef enum { IDLE, SELECT, LOAD, WALK, FILL, FIGHT, WON, LOST, OVER } Step;

static struct {
  const SnesTraining *game;
  Step step;
  int boss, weapon;
  bool full;
  int frames;  /* desde que o passo da preparação começou, ou da luta */
  int wait;
  int boss_hp, still;
  bool weapon_done;
  int attempt;
  bool msu_stale;
} T;

typedef struct Snapshot {
  uint8_t *state;
  int size;
  bool msu_stale;
} Snapshot;
static Snapshot s_snap[SNES_TRAINING_MAX_BOSSES][2];

static Snapshot *snapshot(void) { return &s_snap[T.boss][T.full ? 1 : 0]; }

bool snes_training_active(void) { return T.step != IDLE; }
bool snes_training_busy(void) { return T.step >= SELECT && T.step <= WALK; }
int snes_training_boss(void) { return T.boss; }
int snes_training_frames(void) { return T.step >= FIGHT ? T.frames : 0; }
int snes_training_attempt(void) { return T.attempt; }
bool snes_training_msu_stale(void) { return T.msu_stale; }

float snes_training_progress(void) {
  float p = (float)T.frames / PREPARE_FRAMES;
  return p > 1.0f ? 1.0f : p;
}

void snes_training_stop(void) { T.step = IDLE; }

void snes_training_clear(void) {
  T.step = IDLE;
  for (int i = 0; i < SNES_TRAINING_MAX_BOSSES; i++)
    for (int k = 0; k < 2; k++) {
      free(s_snap[i][k].state);
      memset(&s_snap[i][k], 0, sizeof(s_snap[i][k]));
    }
}

/* No disco: "MHTR", versão (mudar quando a preparação mudar), ROM, MSU-1 e o
 * estado. */
#define FILE_VERSION 2u
#define FILE_HEAD 16
static char s_dir[1100], s_id[32];

void snes_training_set_dir(const char *dir, const char *id) {
  snprintf(s_dir, sizeof(s_dir), "%s", dir);
  snprintf(s_id, sizeof(s_id), "%s", id);
}

static bool file_path(char *path, size_t n, int boss, bool full) {
  if (!s_dir[0]) return false;
  snprintf(path, n, "%s%s-treino-%d-%s.sav", s_dir, s_id, boss + 1, full ? "full" : "none");
  return true;
}

/* A ROM carregada (com tradução, é outra: o estado não serve). */
static uint32_t rom_hash(void) {
  uint32_t size = 0, h = 2166136261u;
  const uint8_t *rom = snes_frame_rom(&size);
  for (uint32_t i = 0; rom && i < size; i++) h = (h ^ rom[i]) * 16777619u;
  return h;
}

static void file_head(uint8_t *head, bool msu_stale) {
  const uint32_t v[2] = {FILE_VERSION, rom_hash()};
  memset(head, 0, FILE_HEAD);
  memcpy(head, "MHTR", 4);
  memcpy(head + 4, v, 8);
  head[12] = msu_stale ? 1 : 0;
}

static void write_snapshot(const Snapshot *s) {
  char path[1200];
  uint8_t *data = (uint8_t *)malloc(FILE_HEAD + (size_t)s->size);
  if (!data || !file_path(path, sizeof(path), T.boss, T.full)) {
    free(data);
    return;
  }
  file_head(data, s->msu_stale);
  memcpy(data + FILE_HEAD, s->state, (size_t)s->size);
  fs_write_all(path, data, FILE_HEAD + (size_t)s->size);
  free(data);
}

static bool read_snapshot(Snapshot *s, int boss, bool full) {
  char path[1200];
  size_t size = 0;
  uint8_t *data = file_path(path, sizeof(path), boss, full) ? fs_read_all(path, &size, 1 << 20) : NULL;
  if (!data) return false;
  uint8_t head[FILE_HEAD];
  file_head(head, false);
  if (size > FILE_HEAD && memcmp(data, head, 12) == 0) {
    s->state = (uint8_t *)malloc(size - FILE_HEAD);
    if (s->state) memcpy(s->state, data + FILE_HEAD, size - FILE_HEAD);
    s->size = (int)(size - FILE_HEAD);
    s->msu_stale = data[12] != 0;
  }
  free(data);
  return s->state != NULL;
}

bool snes_training_cached(const SnesTraining *t, int boss, bool full) {
  if (t != T.game) snes_training_clear();
  T.game = t;
  Snapshot *s = &s_snap[boss][full ? 1 : 0];
  return s->state || read_snapshot(s, boss, full);
}

static void begin_fight(void) {
  T.step = FILL;
  T.frames = T.boss_hp = T.still = 0;
  T.weapon_done = false;
}

bool snes_training_restart(void) {
  const Snapshot *s = snapshot();
  if (!s->state || !snes_memstate_load(s->state, s->size)) return false;
  T.msu_stale = s->msu_stale;
  T.attempt++;
  begin_fight();
  return true;
}

bool snes_training_start(const SnesTraining *t, int boss, int weapon, bool full) {
  if (boss < 0 || boss >= t->boss_count) return false;
  T.boss = boss;
  T.weapon = weapon;
  T.full = full;
  T.attempt = 0;
  if (snes_training_cached(t, boss, full) && snes_training_restart()) return true;
  T.step = SELECT;
  T.frames = T.wait = 0;
  return true;
}

void snes_training_rewound(int frames) {
  if (T.step == WON || T.step == LOST) { /* o relógio só volta do golpe final para trás */
    int since = (T.step == WON ? WON_WAIT : LOST_WAIT) - T.wait;
    if (frames < since) {
      T.wait += frames;
      return;
    }
    frames -= since;
    T.step = FIGHT;
  }
  if (T.step == FILL) T.still = 0;
  if (T.step != FIGHT) return;
  T.frames -= frames;
  if (T.frames <= 0) begin_fight(); /* antes do começo: a barra do chefe enche de novo */
}

uint16_t snes_training_buttons(uint16_t player) {
  switch (T.step) {
  case SELECT: { /* confirma a fase, seja qual for a do cursor */
    const uint8_t *r = snes_frame_wram();
    bool select = r && r[T.game->mode] == 2 && r[T.game->submode] == 0;
    return select && T.frames % 16 < 3 ? T.game->confirm : 0;
  }
  case LOAD: return 0;
  case WALK: return 1u << SNES_RIGHT;
  default: return player;
  }
}

SnesTrainingEvent snes_training_after_frame(bool msu_stale) {
  uint8_t *r = snes_frame_wram();
  const SnesTraining *g = T.game;
  if (T.step == IDLE || !r) return SNES_TRAINING_NONE;
  T.frames++;
  uint16_t obj = (uint16_t)(r[g->boss] | r[g->boss + 1] << 8);
  int hp = obj && obj < 0x2000 ? r[obj + OBJ_HP] & 0x7F : 0;
  switch (T.step) {
  case SELECT:
    if (r[g->mode] == 2 && r[g->submode] != 0) {
      r[g->stage] = (uint8_t)(T.boss + 1); /* a fase do cursor, lida nos quadros seguintes */
      T.step = LOAD;
    }
    break;
  case LOAD:
    r[g->return_point] = g->checkpoint[T.boss];
    if (r[g->submode] == 4) T.step = WALK;
    break;
  case WALK:
    if (!obj) break;
    g->refill(false);
    {
      Snapshot *s = snapshot();
      s->state = snes_memstate_save(&s->size);
      s->msu_stale = T.msu_stale = msu_stale;
      if (!s->state) return SNES_TRAINING_FAILED;
      write_snapshot(s);
    }
    T.attempt = 1;
    begin_fight();
    return SNES_TRAINING_READY;
  case FILL: /* a barra enchendo: o X espera */
    T.still = hp && hp == T.boss_hp ? T.still + 1 : 0;
    T.boss_hp = hp;
    if (T.still >= FILL_STILL) {
      T.step = FIGHT;
      T.frames = 0;
      g->refill(true);
    }
    return SNES_TRAINING_NONE;
  case FIGHT:
    if (!T.weapon_done) T.weapon_done = g->hold_weapon(T.weapon);
    if (!hp) {
      T.step = WON;
      T.wait = WON_WAIT;
    } else if (!(r[g->hp] & 0x7F)) {
      T.step = LOST;
      T.wait = LOST_WAIT;
    }
    return SNES_TRAINING_NONE;
  case WON:
  case LOST:
    T.frames--; /* o relógio parou no golpe final */
    if (--T.wait > 0) return SNES_TRAINING_NONE;
    {
      bool won = T.step == WON;
      T.step = OVER;
      return won ? SNES_TRAINING_WON : SNES_TRAINING_LOST;
    }
  case OVER: /* o resultado está na tela */
    T.frames--;
    return SNES_TRAINING_NONE;
  default: break;
  }
  if (T.frames > PREPARE_LIMIT) {
    fprintf(stderr, "treino: não chegou ao chefe %d (passo %d)\n", T.boss + 1, (int)T.step);
    T.step = IDLE;
    return SNES_TRAINING_FAILED;
  }
  return SNES_TRAINING_NONE;
}

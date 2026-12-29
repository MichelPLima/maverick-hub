/* Rebobinar: ver snes_rewind.h. */
#include "snes_rewind.h"

#include <stdlib.h>

#include "snes.h"
#include "util/state_ring.h"

extern Snes *snesrecomp_get_snes(void);

#define STATE_MAX (1 << 20)     /* folga: o do SNES tem uns 330 KB */
#define ARENA_BYTES (32 << 20)

static StateRing *s_ring;
static int s_wait;

bool snes_rewind_enabled(void) { return s_ring != NULL; }
int snes_rewind_count(void) { return s_ring ? state_ring_count(s_ring) : 0; }
int snes_rewind_bytes(void) { return s_ring ? (int)state_ring_bytes(s_ring) : 0; }

float snes_rewind_seconds(void) {
  int n = snes_rewind_count();
  return n ? (float)((n - 1) * SNES_REWIND_STEP) / 60.0f : 0.0f;
}

void snes_rewind_clear(void) {
  if (s_ring) state_ring_clear(s_ring);
  s_wait = 0;
}

void snes_rewind_set_enabled(bool on) {
  if (on == (s_ring != NULL)) return;
  s_wait = 0;
  if (on) {
    s_ring = state_ring_create(STATE_MAX, ARENA_BYTES);
  } else {
    state_ring_free(s_ring);
    s_ring = NULL;
  }
}

void snes_rewind_push(uint8_t tag) {
  if (!s_ring) return;
  if (++s_wait < SNES_REWIND_STEP) return;
  s_wait = 0;
  Snes *s = snesrecomp_get_snes();
  if (!s) return;
  int size = snes_saveState(s, state_ring_next(s_ring));
  if (size > 0) state_ring_commit(s_ring, (size_t)size, tag);
}

bool snes_rewind_pop(uint8_t *tag) {
  Snes *s = snesrecomp_get_snes();
  size_t size = 0;
  const uint8_t *state = s_ring && s ? state_ring_top(s_ring, &size, tag) : NULL;
  if (!state || !snes_loadState(s, (uint8_t *)state, (int)size)) return false;
  s_wait = 0;
  state_ring_drop(s_ring);
  return true;
}

uint8_t *snes_memstate_save(int *size) {
  Snes *s = snesrecomp_get_snes();
  uint8_t *b = s ? (uint8_t *)malloc(STATE_MAX) : NULL;
  if (!b) return NULL;
  *size = snes_saveState(s, b);
  uint8_t *fit = (uint8_t *)realloc(b, (size_t)*size);
  return fit ? fit : b;
}

bool snes_memstate_load(const uint8_t *state, int size) {
  Snes *s = snesrecomp_get_snes();
  return s && state && size > 0 && snes_loadState(s, (uint8_t *)state, size);
}

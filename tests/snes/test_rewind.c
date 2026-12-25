/* Rebobinar (backends/snes/snes_rewind.c) com um console de mentira: cada
 * estado que volta tem que ser igual ao que foi guardado, byte a byte, também
 * depois que a área de memória deu a volta. */
#include "snes_rewind.h"

#include <stdlib.h>
#include <string.h>

#include "../core/test_main.h"
#include "snes.h"

#define SIZE 300003 /* não é múltiplo de 8 */
static uint8_t s_state[SIZE];
static int s_dummy;

Snes *snesrecomp_get_snes(void) { return (Snes *)&s_dummy; }
int snes_saveState(Snes *snes, uint8_t *data) {
  (void)snes;
  if (data) memcpy(data, s_state, SIZE);
  return SIZE;
}
bool snes_loadState(Snes *snes, uint8_t *data, int size) {
  (void)snes;
  if (size != SIZE) return false;
  memcpy(s_state, data, SIZE);
  return true;
}

static uint32_t s_seed = 1;
static uint32_t rnd(void) {
  s_seed = s_seed * 1664525u + 1013904223u;
  return s_seed >> 8;
}

static uint32_t hash(void) {
  uint32_t h = 2166136261u;
  for (int i = 0; i < SIZE; i++) h = (h ^ s_state[i]) * 16777619u;
  return h;
}

/* Um quadro: um trecho corrido (o eco do som) e mudanças espalhadas. */
static void step(int bytes) {
  int at = (int)(rnd() % (SIZE - bytes));
  for (int i = 0; i < bytes; i++) s_state[at + i] = (uint8_t)rnd();
  for (int i = 0; i < 300; i++) s_state[rnd() % SIZE] = (uint8_t)rnd();
}

#define STATES 9000
static uint32_t s_hash[STATES];

static void forward(int from, int to, int bytes) {
  for (int k = from; k < to; k++) {
    step(bytes);
    s_hash[k] = hash();
    for (int i = 0; i < SNES_REWIND_STEP; i++) snes_rewind_push((uint8_t)k);
  }
}

static void back(int newest, int count) {
  for (int k = newest; k > newest - count; k--) {
    uint8_t tag = 0;
    bool ok = snes_rewind_pop(&tag);
    CHECK(ok);
    CHECK(tag == (uint8_t)k);
    CHECK(hash() == s_hash[k]);
  }
}

int main(void) {
  uint8_t tag;
  CHECK(!snes_rewind_pop(&tag)); /* desligado */
  snes_rewind_set_enabled(true);
  CHECK(snes_rewind_enabled());
  CHECK(!snes_rewind_pop(&tag)); /* vazio */

  forward(0, 50, 4000);
  CHECK(snes_rewind_count() == 50);
  back(49, 30);
  /* Segue dali e volta até o primeiro; no fim, fica nele. */
  forward(20, 40, 4000);
  back(39, 40);
  CHECK(snes_rewind_pop(&tag) && hash() == s_hash[0]);
  CHECK(snes_rewind_pop(&tag) && hash() == s_hash[0]);

  /* Enche a área mais de uma vez: ficam os mais novos. */
  snes_rewind_clear();
  CHECK(snes_rewind_count() == 0);
  forward(0, 700, 120000);
  int n = snes_rewind_count();
  CHECK(n > 100 && n < 700);
  back(699, n);
  forward(700 - n + 1, 700, 90000);
  back(699, 200);

  /* E o limite de estados, com diferenças pequenas. */
  snes_rewind_clear();
  s_seed = 7;
  forward(0, STATES, 64);
  CHECK(snes_rewind_count() <= 8193);
  back(STATES - 1, 300);
  snes_rewind_set_enabled(false);
  CHECK(snes_rewind_count() == 0);
  return TEST_RESULT();
}

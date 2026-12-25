/* Rebobinar: ver snes_rewind.h. */
#include "snes_rewind.h"

#include <stdlib.h>
#include <string.h>

#include "snes.h"

extern Snes *snesrecomp_get_snes(void);

#define STATE_MAX (1 << 20)     /* folga: o do SNES tem uns 330 KB */
#define ARENA_BYTES (32 << 20)
#define MAX_ENTRIES 8192

/* Diferença guardada: pares (palavras iguais a pular, palavras diferentes) de
 * 16 bits, cada um seguido das palavras de 8 bytes em XOR. */
typedef struct Entry {
  uint32_t offset, size;
  uint8_t tag; /* do estado que ela reconstrói */
} Entry;

static struct {
  bool on;
  uint8_t *arena;
  uint8_t *cur, *next, *packed; /* STATE_MAX cada (packed com folga) */
  int cur_size;                 /* 0: nenhum estado */
  uint8_t cur_tag;
  Entry entries[MAX_ENTRIES];
  uint32_t first, count; /* fila: a mais velha e quantas */
  uint32_t head;         /* onde a próxima diferença começa na área */
  int wait;
} R;

bool snes_rewind_enabled(void) { return R.on; }
int snes_rewind_count(void) { return R.cur_size ? (int)R.count + 1 : 0; }

int snes_rewind_bytes(void) {
  int n = 0;
  for (uint32_t i = 0; i < R.count; i++) n += (int)R.entries[(R.first + i) % MAX_ENTRIES].size;
  return n;
}

float snes_rewind_seconds(void) { return R.cur_size ? (float)(R.count * SNES_REWIND_STEP) / 60.0f : 0.0f; }

void snes_rewind_clear(void) {
  R.cur_size = 0;
  R.first = R.count = 0;
  R.head = 0;
  R.wait = 0;
}

void snes_rewind_set_enabled(bool on) {
  if (on == R.on) return;
  snes_rewind_clear();
  if (on) {
    R.arena = (uint8_t *)malloc(ARENA_BYTES);
    R.cur = (uint8_t *)calloc(1, STATE_MAX);
    R.next = (uint8_t *)calloc(1, STATE_MAX);
    R.packed = (uint8_t *)malloc(STATE_MAX + STATE_MAX / 2);
    on = R.arena && R.cur && R.next && R.packed;
  }
  if (!on) {
    free(R.arena);
    free(R.cur);
    free(R.next);
    free(R.packed);
    R.arena = R.cur = R.next = R.packed = NULL;
  }
  R.on = on;
}

/* XOR de a e b (words palavras de 8 bytes) em out. Devolve os bytes usados. */
static uint32_t pack(const uint64_t *a, const uint64_t *b, uint32_t words, uint8_t *out) {
  uint32_t n = 0, i = 0;
  while (i < words) {
    uint32_t skip = 0;
    while (i < words && skip < 0xFFFF && a[i] == b[i]) {
      i++;
      skip++;
    }
    uint32_t start = i;
    while (i < words && i - start < 0xFFFF && a[i] != b[i]) i++;
    uint16_t head[2] = {(uint16_t)skip, (uint16_t)(i - start)};
    if (!head[1] && i >= words) break; /* o resto é igual */
    memcpy(out + n, head, 4);
    n += 4;
    for (uint32_t k = start; k < i; k++, n += 8) {
      uint64_t x = a[k] ^ b[k];
      memcpy(out + n, &x, 8);
    }
  }
  return n;
}

static void unpack(uint64_t *a, uint32_t words, const uint8_t *in, uint32_t size) {
  uint32_t i = 0, n = 0;
  while (n + 4 <= size) {
    uint16_t head[2];
    memcpy(head, in + n, 4);
    n += 4;
    i += head[0];
    for (uint32_t k = 0; k < head[1] && i < words && n + 8 <= size; k++, i++, n += 8) {
      uint64_t x;
      memcpy(&x, in + n, 8);
      a[i] ^= x;
    }
  }
}

static void drop_oldest(void) {
  R.first = (R.first + 1) % MAX_ENTRIES;
  R.count--;
}

/* Abre size bytes na área, tirando as diferenças velhas que estão no caminho. */
static uint32_t reserve(uint32_t size) {
  uint32_t at = R.head;
  bool wrapped = at + size > ARENA_BYTES;
  while (R.count) {
    const Entry *e = &R.entries[R.first];
    bool hit;
    if (wrapped) /* sai o que sobrou do fim da área e o que está no começo */
      hit = e->offset >= R.head || e->offset < size;
    else
      hit = e->offset < at + size && e->offset + e->size > at;
    if (!hit && R.count < MAX_ENTRIES) break;
    drop_oldest();
  }
  return wrapped ? 0 : at;
}

void snes_rewind_push(uint8_t tag) {
  if (!R.on) return;
  if (++R.wait < SNES_REWIND_STEP) return;
  R.wait = 0;
  Snes *s = snesrecomp_get_snes();
  if (!s) return;
  int size = snes_saveState(s, R.next);
  if (size <= 0 || size > STATE_MAX) return;
  if (R.cur_size == size) {
    uint32_t n = pack((const uint64_t *)R.cur, (const uint64_t *)R.next, (uint32_t)(size + 7) / 8, R.packed);
    Entry e = {reserve(n), n, R.cur_tag};
    memcpy(R.arena + e.offset, R.packed, n);
    R.entries[(R.first + R.count) % MAX_ENTRIES] = e;
    R.count++;
    R.head = e.offset + n;
  } else {
    R.first = R.count = 0; /* outro tamanho: não dá para comparar */
    R.head = 0;
  }
  uint8_t *t = R.cur;
  R.cur = R.next;
  R.next = t;
  R.cur_size = size;
  R.cur_tag = tag;
}

bool snes_rewind_pop(uint8_t *tag) {
  Snes *s = snesrecomp_get_snes();
  if (!R.on || !s || !R.cur_size) return false;
  if (!snes_loadState(s, R.cur, R.cur_size)) return false;
  if (tag) *tag = R.cur_tag;
  R.wait = 0;
  if (R.count) {
    const Entry *e = &R.entries[(R.first + R.count - 1) % MAX_ENTRIES];
    unpack((uint64_t *)R.cur, (uint32_t)(R.cur_size + 7) / 8, R.arena + e->offset, e->size);
    R.cur_tag = e->tag;
    R.head = e->offset;
    R.count--;
  }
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

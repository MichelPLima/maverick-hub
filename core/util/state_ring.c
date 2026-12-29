/* Estados em sequência: ver state_ring.h. */
#include "util/state_ring.h"

#include <stdlib.h>
#include <string.h>

#define MAX_ENTRIES 8192

/* Diferença guardada: pares (palavras iguais a pular, palavras diferentes) de
 * 16 bits, cada um seguido das palavras de 8 bytes em XOR. */
typedef struct Entry {
  uint32_t offset, size;
  uint8_t tag; /* do estado que ela reconstrói */
} Entry;

struct StateRing {
  size_t state_max;
  uint32_t arena_bytes;
  uint8_t *arena;
  uint8_t *cur, *next, *packed; /* packed com folga */
  size_t cur_size;              /* 0: nenhum estado */
  uint8_t cur_tag;
  Entry entries[MAX_ENTRIES];
  uint32_t first, count; /* fila: a mais velha e quantas */
  uint32_t head;         /* onde a próxima diferença começa na área */
};

StateRing *state_ring_create(size_t state_max, size_t arena) {
  StateRing *r = (StateRing *)calloc(1, sizeof(*r));
  if (!r) return NULL;
  state_max = (state_max + 7) & ~(size_t)7;
  r->state_max = state_max;
  r->arena_bytes = (uint32_t)arena;
  r->arena = (uint8_t *)malloc(arena);
  r->cur = (uint8_t *)calloc(1, state_max);
  r->next = (uint8_t *)calloc(1, state_max);
  r->packed = (uint8_t *)malloc(state_max + state_max / 2);
  if (r->arena && r->cur && r->next && r->packed) return r;
  state_ring_free(r);
  return NULL;
}

void state_ring_free(StateRing *r) {
  if (!r) return;
  free(r->arena);
  free(r->cur);
  free(r->next);
  free(r->packed);
  free(r);
}

void state_ring_clear(StateRing *r) {
  r->cur_size = 0;
  r->first = r->count = 0;
  r->head = 0;
}

int state_ring_count(const StateRing *r) { return r->cur_size ? (int)r->count + 1 : 0; }

size_t state_ring_bytes(const StateRing *r) {
  size_t n = 0;
  for (uint32_t i = 0; i < r->count; i++) n += r->entries[(r->first + i) % MAX_ENTRIES].size;
  return n;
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

static void drop_oldest(StateRing *r) {
  r->first = (r->first + 1) % MAX_ENTRIES;
  r->count--;
}

/* Abre size bytes na área, tirando as diferenças velhas que estão no caminho. */
static uint32_t reserve(StateRing *r, uint32_t size) {
  uint32_t at = r->head;
  bool wrapped = at + size > r->arena_bytes;
  while (r->count) {
    const Entry *e = &r->entries[r->first];
    bool hit;
    if (wrapped) /* sai o que sobrou do fim da área e o que está no começo */
      hit = e->offset >= r->head || e->offset < size;
    else
      hit = e->offset < at + size && e->offset + e->size > at;
    if (!hit && r->count < MAX_ENTRIES) break;
    drop_oldest(r);
  }
  return wrapped ? 0 : at;
}

uint8_t *state_ring_next(StateRing *r) { return r->next; }

void state_ring_commit(StateRing *r, size_t size, uint8_t tag) {
  if (!size || size > r->state_max) return;
  if (r->cur_size == size) {
    uint32_t n = pack((const uint64_t *)r->cur, (const uint64_t *)r->next, (uint32_t)((size + 7) / 8), r->packed);
    if (n > r->arena_bytes) { /* não cabe nem sozinha: recomeça daqui */
      r->first = r->count = 0;
      r->head = 0;
    } else {
      Entry e = {reserve(r, n), n, r->cur_tag};
      memcpy(r->arena + e.offset, r->packed, n);
      r->entries[(r->first + r->count) % MAX_ENTRIES] = e;
      r->count++;
      r->head = e.offset + n;
    }
  } else {
    r->first = r->count = 0; /* outro tamanho: não dá para comparar */
    r->head = 0;
  }
  uint8_t *t = r->cur;
  r->cur = r->next;
  r->next = t;
  r->cur_size = size;
  r->cur_tag = tag;
}

const uint8_t *state_ring_top(const StateRing *r, size_t *size, uint8_t *tag) {
  if (!r->cur_size) return NULL;
  if (size) *size = r->cur_size;
  if (tag) *tag = r->cur_tag;
  return r->cur;
}

void state_ring_drop(StateRing *r) {
  if (!r->cur_size || !r->count) return;
  const Entry *e = &r->entries[(r->first + r->count - 1) % MAX_ENTRIES];
  unpack((uint64_t *)r->cur, (uint32_t)((r->cur_size + 7) / 8), r->arena + e->offset, e->size);
  r->cur_tag = e->tag;
  r->head = e->offset;
  r->count--;
}

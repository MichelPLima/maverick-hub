/*
 * Cabeçalho: "PPFn0", um byte com o método (n - 1) e 50 de descrição. Depois:
 *   1.0: nada;
 *   2.0: tamanho da imagem (4) e o pedaço original (1024);
 *   3.0: tipo da imagem, se traz o pedaço original, se traz os bytes para
 *        desfazer e um vazio; o pedaço, se houver.
 * Registros até o fim: posição (4 bytes; 8 na 3.0), quantidade (1), os bytes
 * e, com desfazer, os originais. Pode haver um texto no fim
 * ("@BEGIN_FILE_ID.DIZ").
 */
#include "mods/ppf.h"

#include <stdlib.h>
#include <string.h>

#define RECORD_MAX 255

typedef struct Record {
  uint64_t offset;
  const uint8_t *data;
  uint32_t size, order;
} Record;

struct PpfPatch {
  const uint8_t *original;
  uint64_t original_at;
  size_t count;
  Record *at; /* logo depois desta struct, por posição */
};

static uint64_t le(const uint8_t *p, int n) {
  uint64_t v = 0;
  for (int i = 0; i < n; i++) v |= (uint64_t)p[i] << (8 * i);
  return v;
}

static int by_offset(const void *a, const void *b) {
  const Record *x = (const Record *)a, *y = (const Record *)b;
  if (x->offset != y->offset) return x->offset < y->offset ? -1 : 1;
  return x->order < y->order ? -1 : 1;
}

/* Lê os registros. out NULL: só conta. false: arquivo cortado. */
static bool records(const uint8_t *d, size_t size, size_t pos, int wide, bool undo, Record *out, size_t *count) {
  static const char k_text[] = "@BEGIN_FILE_ID.DIZ";
  size_t n = 0;
  while (pos < size) {
    if (size - pos >= sizeof(k_text) - 1 && memcmp(d + pos, k_text, sizeof(k_text) - 1) == 0) break;
    if (size - pos < (size_t)wide + 1) return false;
    uint64_t offset = le(d + pos, wide);
    uint32_t len = d[pos + wide];
    pos += (size_t)wide + 1;
    size_t whole = undo ? (size_t)len * 2 : len;
    if (!len || size - pos < whole) return false;
    if (out) out[n] = (Record){offset, d + pos, len, (uint32_t)n};
    n++;
    pos += whole;
  }
  *count = n;
  return n > 0;
}

PpfPatch *ppf_open(const uint8_t *d, size_t size) {
  if (size < 56 || memcmp(d, "PPF", 3) != 0 || d[4] != '0' || d[3] < '1' || d[3] > '3') return NULL;
  int version = d[3] - '0', wide = version == 3 ? 8 : 4;
  size_t pos = 56, count;
  const uint8_t *original = NULL;
  uint64_t original_at = 0x9320; /* o descritor do volume, num .bin */
  bool undo = false;
  if (version == 2) {
    if (size < pos + 4 + PPF_BLOCK) return NULL;
    original = d + pos + 4;
    pos += 4 + PPF_BLOCK;
  } else if (version == 3) {
    if (size < pos + 4) return NULL;
    if (d[pos] == 1) original_at = 0x80A0; /* imagem .gi */
    undo = d[pos + 2] != 0;
    if (d[pos + 1]) {
      if (size < pos + 4 + PPF_BLOCK) return NULL;
      original = d + pos + 4;
      pos += PPF_BLOCK;
    }
    pos += 4;
  }
  if (!records(d, size, pos, wide, undo, NULL, &count)) return NULL;
  PpfPatch *p = (PpfPatch *)malloc(sizeof(*p) + count * sizeof(Record));
  if (!p) return NULL;
  p->original = original;
  p->original_at = original_at;
  p->count = count;
  p->at = (Record *)(p + 1);
  records(d, size, pos, wide, undo, p->at, &count);
  qsort(p->at, count, sizeof(Record), by_offset);
  return p;
}

void ppf_free(PpfPatch *p) { free(p); }

const uint8_t *ppf_original(const PpfPatch *p, uint64_t *offset) {
  *offset = p->original_at;
  return p->original;
}

uint64_t ppf_end(const PpfPatch *p) {
  uint64_t end = 0;
  for (size_t i = 0; i < p->count; i++)
    if (p->at[i].offset + p->at[i].size > end) end = p->at[i].offset + p->at[i].size;
  return end;
}

void ppf_apply(const PpfPatch *p, uint64_t offset, uint8_t *buf, size_t n) {
  /* O primeiro registro que ainda pode tocar o pedaço. */
  uint64_t from = offset > RECORD_MAX ? offset - RECORD_MAX : 0, end = offset + n;
  size_t lo = 0, hi = p->count;
  while (lo < hi) {
    size_t m = (lo + hi) / 2;
    if (p->at[m].offset < from) lo = m + 1;
    else hi = m;
  }
  for (size_t i = lo; i < p->count && p->at[i].offset < end; i++) {
    const Record *r = &p->at[i];
    uint64_t a = r->offset > offset ? r->offset : offset, b = r->offset + r->size < end ? r->offset + r->size : end;
    if (a < b) memcpy(buf + (a - offset), r->data + (a - r->offset), (size_t)(b - a));
  }
}

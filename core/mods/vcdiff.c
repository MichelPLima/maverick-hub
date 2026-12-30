/*
 * Arquivo: D6 C3 C4 00, indicadores (1: compressão secundária, 2: tabela de
 * códigos própria, 4: texto do programa), e as janelas até o fim:
 *   indicador (1: segmento da origem, 2: do próprio resultado, 4: Adler-32);
 *   tamanho e posição do segmento; tamanho do resto; tamanho do resultado;
 *   quais seções vêm comprimidas; tamanho das três seções; a soma; as seções:
 *   dados, instruções e endereços.
 * Números: 7 bits por byte, do mais alto para o mais baixo, o último sem o bit
 * 7. Cada seção comprimida começa com o tamanho que ela tem aberta.
 */
#include "mods/vcdiff.h"

#include <stdlib.h>
#include <string.h>

#include "mods/lzma2.h"

#define WINDOW_MAX (64u << 20)
#define SECONDARY_LZMA 2

enum { NOOP, ADD, RUN, COPY };
enum { SECTION_DATA, SECTION_INST, SECTION_ADDR, SECTIONS };

typedef struct Code {
  uint8_t kind[2], size[2], mode[2];
} Code;

/* A tabela de códigos do RFC 3284, seção 5.6. */
static void make_codes(Code *t) {
  memset(t, 0, 256 * sizeof(*t));
  int n = 0;
  t[n++].kind[0] = RUN;
  for (int s = 0; s <= 17; s++) t[n++] = (Code){{ADD, NOOP}, {(uint8_t)s, 0}, {0, 0}};
  for (int m = 0; m < 9; m++) {
    t[n++] = (Code){{COPY, NOOP}, {0, 0}, {(uint8_t)m, 0}};
    for (int s = 4; s <= 18; s++) t[n++] = (Code){{COPY, NOOP}, {(uint8_t)s, 0}, {(uint8_t)m, 0}};
  }
  for (int m = 0; m < 9; m++)
    for (int a = 1; a <= 4; a++)
      for (int c = 4; c <= (m < 6 ? 6 : 4); c++)
        t[n++] = (Code){{ADD, COPY}, {(uint8_t)a, (uint8_t)c}, {0, (uint8_t)m}};
  for (int m = 0; m < 9; m++) t[n++] = (Code){{COPY, ADD}, {4, 1}, {(uint8_t)m, 0}};
}

typedef struct Reader {
  const uint8_t *at, *end;
  bool bad;
} Reader;

static uint8_t byte(Reader *r) {
  if (r->at < r->end) return *r->at++;
  r->bad = true;
  return 0;
}

static uint64_t number(Reader *r) {
  uint64_t v = 0;
  for (int i = 0; i < 9; i++) {
    uint8_t c = byte(r);
    v = v << 7 | (c & 127);
    if (!(c & 128)) return v;
  }
  r->bad = true;
  return 0;
}

static const uint8_t *take(Reader *r, uint64_t n) {
  if (n > (uint64_t)(r->end - r->at)) {
    r->bad = true;
    n = 0;
  }
  const uint8_t *p = r->at;
  r->at += n;
  return p;
}

static uint32_t adler32(const uint8_t *d, size_t n) {
  uint32_t a = 1, b = 0;
  while (n) {
    size_t k = n < 5552 ? n : 5552;
    n -= k;
    while (k--) {
      a += *d++;
      b += a;
    }
    a %= 65521;
    b %= 65521;
  }
  return b << 16 | a;
}

typedef struct Window {
  uint64_t at;         /* no resultado */
  uint64_t begin, len; /* segmento da origem */
  uint8_t *out;
  size_t size;
  Reader data, inst, addr;
} Window;

/* Um COPY: da origem, do que a janela já fez, ou começando numa e entrando na
 * outra. */
static PatchStatus copy(Window *w, size_t *done, uint64_t a, size_t size, const VcdiffIo *io) {
  if (a < w->len) {
    size_t n = w->len - a < size ? (size_t)(w->len - a) : size;
    if (!io->read(io->user, w->begin + a, w->out + *done, n)) return PATCH_WRONG_SOURCE;
    if (io->copied) io->copied(io->user, w->at + *done, w->begin + a, n);
    *done += n;
    size -= n;
    a = w->len;
  }
  if (!size) return PATCH_OK;
  a -= w->len;
  if (a >= *done) return PATCH_BAD_FORMAT;
  for (size_t i = 0; i < size; i++) w->out[*done + i] = w->out[(size_t)a + i]; /* pode se repetir */
  *done += size;
  return PATCH_OK;
}

static PatchStatus run_window(Window *w, const Code *codes, const VcdiffIo *io) {
  uint64_t near_at[4] = {0};
  uint64_t same[3 * 256] = {0};
  int slot = 0;
  size_t done = 0;
  while (w->inst.at < w->inst.end) {
    const Code *c = &codes[byte(&w->inst)];
    for (int k = 0; k < 2; k++) {
      if (c->kind[k] == NOOP) continue;
      uint64_t size = c->size[k] ? c->size[k] : number(&w->inst);
      if (w->inst.bad || size > w->size - done) return PATCH_BAD_FORMAT;
      if (c->kind[k] == ADD) {
        const uint8_t *p = take(&w->data, size);
        if (w->data.bad) return PATCH_BAD_FORMAT;
        memcpy(w->out + done, p, (size_t)size);
        done += (size_t)size;
      } else if (c->kind[k] == RUN) {
        memset(w->out + done, byte(&w->data), (size_t)size);
        if (w->data.bad) return PATCH_BAD_FORMAT;
        done += (size_t)size;
      } else {
        const uint64_t here = w->len + done;
        const int m = c->mode[k];
        uint64_t a = m < 6 ? number(&w->addr) : same[(m - 6) * 256 + byte(&w->addr)];
        if (m == 1) a = here - a;
        else if (m >= 2 && m < 6) a += near_at[m - 2];
        if (w->addr.bad || a >= here) return PATCH_BAD_FORMAT;
        near_at[slot] = a;
        slot = (slot + 1) & 3;
        same[a % 768] = a;
        PatchStatus st = copy(w, &done, a, (size_t)size, io);
        if (st != PATCH_OK) return st;
      }
    }
  }
  return done == w->size ? PATCH_OK : PATCH_BAD_FORMAT;
}

/* A seção aberta. Cada uma das três é uma corrente só, do começo ao fim. */
static bool open_section(Reader *s, Lzma2 **z) {
  uint64_t size = number(s);
  if (s->bad || size > WINDOW_MAX) return false;
  if (!*z && size) {
    size_t used;
    *z = lzma2_open_xz(s->at, (size_t)(s->end - s->at), &used);
    if (!*z) return false;
    s->at += used;
  }
  if (!size) {
    s->end = s->at;
    return true;
  }
  const uint8_t *p = lzma2_piece(*z, s->at, (size_t)(s->end - s->at), (size_t)size);
  if (!p) return false;
  s->at = p;
  s->end = p + size;
  return true;
}

bool vcdiff_detect(const uint8_t *d, size_t n) { return n >= 5 && memcmp(d, "\xD6\xC3\xC4", 4) == 0; }

PatchStatus vcdiff_apply(const uint8_t *patch, size_t size, const VcdiffIo *io) {
  if (!vcdiff_detect(patch, size)) return PATCH_BAD_FORMAT;
  Reader r = {patch + 4, patch + size, false};
  const uint8_t flags = byte(&r);
  const int secondary = flags & 1 ? byte(&r) : 0;
  if (flags & 2) return PATCH_BAD_FORMAT;
  if (flags & 4) take(&r, number(&r));
  Code codes[256];
  make_codes(codes);
  Lzma2 *z[SECTIONS] = {NULL};
  uint8_t *out = NULL;
  size_t cap = 0;
  uint64_t at = 0;
  PatchStatus st = r.bad || r.at == r.end ? PATCH_BAD_FORMAT : PATCH_OK;
  while (st == PATCH_OK && r.at < r.end) {
    Window w = {0};
    const uint8_t kind = byte(&r);
    if (kind & 1) {
      w.len = number(&r);
      w.begin = number(&r);
    }
    number(&r);
    const uint64_t made = number(&r);
    const uint8_t packed = byte(&r);
    uint64_t sizes[SECTIONS];
    for (int i = 0; i < SECTIONS; i++) sizes[i] = number(&r);
    const uint8_t *sum = take(&r, kind & 4 ? 4 : 0);
    Reader s[SECTIONS];
    for (int i = 0; i < SECTIONS; i++) {
      s[i].at = take(&r, sizes[i]);
      s[i].end = r.at;
      s[i].bad = false;
    }
    if (r.bad || kind & 2 || made > WINDOW_MAX || (packed && secondary != SECONDARY_LZMA)) {
      st = PATCH_BAD_FORMAT;
      break;
    }
    for (int i = 0; i < SECTIONS && st == PATCH_OK; i++)
      if (packed >> i & 1 && !open_section(&s[i], &z[i])) st = PATCH_BAD_FORMAT;
    if (st != PATCH_OK) break;
    if (made > cap) {
      free(out);
      cap = (size_t)made;
      out = (uint8_t *)malloc(cap);
      if (!out) {
        st = PATCH_NO_MEMORY;
        break;
      }
    }
    w.at = at;
    w.out = out;
    w.size = (size_t)made;
    w.data = s[SECTION_DATA];
    w.inst = s[SECTION_INST];
    w.addr = s[SECTION_ADDR];
    st = run_window(&w, codes, io);
    if (st == PATCH_OK && kind & 4 &&
        adler32(out, w.size) != ((uint32_t)sum[0] << 24 | (uint32_t)sum[1] << 16 | (uint32_t)sum[2] << 8 | sum[3]))
      st = PATCH_WRONG_SOURCE;
    if (st == PATCH_OK && !io->window(io->user, at, out, w.size)) st = PATCH_NO_MEMORY;
    at += made;
  }
  for (int i = 0; i < SECTIONS; i++) lzma2_free(z[i]);
  free(out);
  return st;
}

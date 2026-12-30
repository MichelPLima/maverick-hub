/*
 * LZMA2 pela especificação do formato: blocos com 1 byte de controle.
 *   0: fim; 1: sem compressão, esquece o dicionário; 2: sem compressão;
 *   0x80 em diante: LZMA. Os bits 5 e 6 dizem o que recomeça: nada, o estado, o
 *   estado com novos parâmetros, ou tudo isso e o dicionário.
 */
#include "mods/lzma2.h"

#include <stdlib.h>
#include <string.h>

#define STATES 12
#define POS_STATES 16
#define PROB_INIT 1024
#define MATCH_MIN 2
#define DICT_MAX (64u << 20)

typedef struct LenCoder {
  uint16_t choice[2];
  uint16_t low[POS_STATES][8], mid[POS_STATES][8], high[256];
} LenCoder;

typedef struct Probs {
  uint16_t match[STATES][POS_STATES], rep[STATES], rep0[STATES], rep1[STATES], rep2[STATES];
  uint16_t rep0_long[STATES][POS_STATES];
  uint16_t slot[4][64], special[128], align[16];
  LenCoder len, rep_len;
  uint16_t literal[0x300 << 4];
} Probs;

struct Lzma2 {
  uint32_t dict_size;
  uint8_t *buf; /* o dicionário, seguido do que está sendo feito */
  size_t cap, pos;
  size_t base;  /* onde o dicionário começou, para as posições */
  size_t valid; /* quanto dá para citar */
  bool ready;   /* já houve um recomeço com parâmetros */
  int lc, lp, pb;
  uint32_t state, rep[4];
  Probs p;
};

static void reset_state(Lzma2 *z) {
  uint16_t *p = (uint16_t *)&z->p;
  for (size_t i = 0; i < sizeof(z->p) / 2; i++) p[i] = PROB_INIT;
  z->state = 0;
  memset(z->rep, 0, sizeof(z->rep));
}

static bool set_props(Lzma2 *z, uint8_t v) {
  if (v >= 9 * 5 * 5) return false;
  z->lc = v % 9;
  z->lp = v / 9 % 5;
  z->pb = v / 45;
  return z->lc + z->lp <= 4;
}

/* --- decodificador aritmético -------------------------------------------------- */

typedef struct Range {
  const uint8_t *in, *end;
  uint32_t range, code;
  bool over; /* pediu mais do que havia */
} Range;

static inline void normalize(Range *r) {
  if (r->range >= 1u << 24) return;
  r->range <<= 8;
  if (r->in < r->end) {
    r->code = r->code << 8 | *r->in++;
  } else {
    r->code <<= 8;
    r->over = true;
  }
}

static inline uint32_t bit(Range *r, uint16_t *prob) {
  normalize(r);
  uint32_t p = *prob, bound = (r->range >> 11) * p;
  if (r->code < bound) {
    r->range = bound;
    *prob = (uint16_t)(p + ((2048 - p) >> 5));
    return 0;
  }
  r->range -= bound;
  r->code -= bound;
  *prob = (uint16_t)(p - (p >> 5));
  return 1;
}

static inline uint32_t tree(Range *r, uint16_t *probs, int bits) {
  uint32_t m = 1;
  for (int i = 0; i < bits; i++) m = m << 1 | bit(r, &probs[m]);
  return m - (1u << bits);
}

static inline uint32_t tree_reverse(Range *r, uint16_t *probs, int bits) {
  uint32_t m = 1, v = 0;
  for (int i = 0; i < bits; i++) {
    uint32_t b = bit(r, &probs[m]);
    m = m << 1 | b;
    v |= b << i;
  }
  return v;
}

static uint32_t direct(Range *r, int bits) {
  uint32_t v = 0;
  while (bits--) {
    normalize(r);
    r->range >>= 1;
    uint32_t b = r->code >= r->range;
    if (b) r->code -= r->range;
    v = v << 1 | b;
  }
  return v;
}

/* Os índices das árvores começam em 1; nas de 3 bits, probs[0] não é usado. */
static uint32_t length(Range *r, LenCoder *l, uint32_t pos_state) {
  if (!bit(r, &l->choice[0])) return tree(r, l->low[pos_state], 3);
  if (!bit(r, &l->choice[1])) return 8 + tree(r, l->mid[pos_state], 3);
  return 16 + tree(r, l->high, 8);
}

static uint32_t distance(Lzma2 *z, Range *r, uint32_t len) {
  uint32_t slot = tree(r, z->p.slot[len < 4 ? len : 3], 6);
  if (slot < 4) return slot;
  int bits = (int)(slot >> 1) - 1;
  uint32_t d = (2 | (slot & 1)) << bits;
  if (slot < 14) return d + tree_reverse(r, &z->p.special[d - slot], bits);
  d += direct(r, bits - 4) << 4;
  return d + tree_reverse(r, z->p.align, 4);
}

/* --- blocos --------------------------------------------------------------------- */

static bool lzma_block(Lzma2 *z, const uint8_t *in, size_t n, size_t out_n) {
  if (n < 5 || in[0]) return false;
  Range r = {in + 5, in + n, 0xFFFFFFFFu, (uint32_t)in[1] << 24 | (uint32_t)in[2] << 16 | (uint32_t)in[3] << 8 | in[4],
             false};
  Probs *p = &z->p;
  uint8_t *buf = z->buf;
  size_t pos = z->pos, end = pos + out_n;
  const size_t begin = pos;
  uint32_t state = z->state, rep0 = z->rep[0], rep1 = z->rep[1], rep2 = z->rep[2], rep3 = z->rep[3];
  const uint32_t pos_mask = (1u << z->pb) - 1, lit_mask = (1u << z->lp) - 1;
  while (pos < end) {
    if (r.over) return false;
    const uint32_t at = (uint32_t)(pos - z->base), ps = at & pos_mask;
    const size_t have = z->valid + (pos - begin);
    if (!bit(&r, &p->match[state][ps])) {
      uint32_t prev = have ? buf[pos - 1] : 0;
      uint16_t *lit = &p->literal[0x300u * (((at & lit_mask) << z->lc) + (prev >> (8 - z->lc)))];
      uint32_t m = 1;
      if (state >= 7) {
        if (rep0 >= have) return false;
        uint32_t like = buf[pos - rep0 - 1], off = 0x100;
        do {
          like <<= 1;
          uint32_t b = bit(&r, &lit[off + (like & off) + m]);
          m = m << 1 | b;
          off &= b ? like : ~like;
        } while (m < 0x100);
      } else {
        do m = m << 1 | bit(&r, &lit[m]);
        while (m < 0x100);
      }
      buf[pos++] = (uint8_t)m;
      state = state < 4 ? 0 : state < 10 ? state - 3 : state - 6;
      continue;
    }
    uint32_t len;
    if (!bit(&r, &p->rep[state])) {
      rep3 = rep2;
      rep2 = rep1;
      rep1 = rep0;
      len = length(&r, &p->len, ps);
      rep0 = distance(z, &r, len);
      state = state < 7 ? 7 : 10;
    } else {
      if (!bit(&r, &p->rep0[state])) {
        if (!bit(&r, &p->rep0_long[state][ps])) {
          if (rep0 >= have) return false;
          buf[pos] = buf[pos - rep0 - 1];
          pos++;
          state = state < 7 ? 9 : 11;
          continue;
        }
      } else {
        uint32_t d;
        if (!bit(&r, &p->rep1[state])) {
          d = rep1;
        } else {
          if (!bit(&r, &p->rep2[state])) {
            d = rep2;
          } else {
            d = rep3;
            rep3 = rep2;
          }
          rep2 = rep1;
        }
        rep1 = rep0;
        rep0 = d;
      }
      len = length(&r, &p->rep_len, ps);
      state = state < 7 ? 8 : 11;
    }
    len += MATCH_MIN;
    if (rep0 >= have || len > end - pos) return false;
    const uint8_t *from = buf + pos - rep0 - 1;
    uint8_t *to = buf + pos;
    if (rep0 + 1 >= len) memcpy(to, from, len);
    else
      for (uint32_t i = 0; i < len; i++) to[i] = from[i];
    pos += len;
  }
  z->state = state;
  z->rep[0] = rep0;
  z->rep[1] = rep1;
  z->rep[2] = rep2;
  z->rep[3] = rep3;
  z->pos = pos;
  z->valid += out_n;
  return !r.over;
}

/* Lugar para mais n bytes, com o dicionário antes deles. */
static bool room(Lzma2 *z, size_t n) {
  size_t keep = z->valid < z->dict_size ? z->valid : z->dict_size;
  if (z->pos > keep) {
    memmove(z->buf, z->buf + z->pos - keep, keep);
    z->base -= z->pos - keep; /* dá a volta: só a diferença importa */
    z->pos = keep;
  }
  z->valid = keep;
  if (z->cap >= keep + n) return true;
  uint8_t *b = (uint8_t *)realloc(z->buf, keep + n);
  if (!b) return false;
  z->buf = b;
  z->cap = keep + n;
  return true;
}

const uint8_t *lzma2_piece(Lzma2 *z, const uint8_t *in, size_t n, size_t out_n) {
  if (!room(z, out_n)) return NULL;
  const size_t begin = z->pos;
  while (n && z->pos - begin < out_n) {
    const uint8_t c = in[0];
    const size_t left = out_n - (z->pos - begin);
    if (c < 0x80) {
      if (n < 4 || c == 0 || c > 2) return NULL;
      size_t len = ((size_t)in[1] << 8 | in[2]) + 1;
      if (len > n - 3 || len > left) return NULL;
      if (c == 1) {
        z->base = z->pos;
        z->valid = 0;
      }
      memcpy(z->buf + z->pos, in + 3, len);
      z->pos += len;
      z->valid += len;
      in += 3 + len;
      n -= 3 + len;
      continue;
    }
    const int reset = c >> 5 & 3;
    const size_t head = reset >= 2 ? 6 : 5;
    if (n < head) return NULL;
    size_t len = ((size_t)(c & 31) << 16 | (size_t)in[1] << 8 | in[2]) + 1, packed = ((size_t)in[3] << 8 | in[4]) + 1;
    if (packed > n - head || len > left) return NULL;
    if (reset == 3) {
      z->base = z->pos;
      z->valid = 0;
    }
    if (reset >= 2) {
      if (!set_props(z, in[5])) return NULL;
      z->ready = true;
    }
    if (!z->ready) return NULL;
    if (reset) reset_state(z);
    if (!lzma_block(z, in + head, packed, len)) return NULL;
    in += head + packed;
    n -= head + packed;
  }
  return z->pos - begin == out_n ? z->buf + begin : NULL;
}

/* --- começo ------------------------------------------------------------------------ */

Lzma2 *lzma2_open(uint8_t prop) {
  if (prop > 40) return NULL;
  uint64_t size = prop == 40 ? 0xFFFFFFFFu : (uint64_t)(2 | (prop & 1)) << (prop / 2 + 11);
  if (size > DICT_MAX) return NULL;
  Lzma2 *z = (Lzma2 *)calloc(1, sizeof(*z));
  if (z) z->dict_size = (uint32_t)size;
  return z;
}

Lzma2 *lzma2_open_xz(const uint8_t *in, size_t n, size_t *used) {
  static const uint8_t magic[6] = {0xFD, '7', 'z', 'X', 'Z', 0};
  if (n < 24 || memcmp(in, magic, 6) != 0 || !in[12]) return NULL;
  const size_t size = ((size_t)in[12] + 1) * 4;
  /* Um filtro só (LZMA2, com um byte de parâmetro), sem os tamanhos. */
  if (n < 12 + size || in[13] || in[14] != 0x21 || in[15] != 1) return NULL;
  *used = 12 + size;
  return lzma2_open(in[16]);
}

void lzma2_free(Lzma2 *z) {
  if (!z) return;
  free(z->buf);
  free(z);
}

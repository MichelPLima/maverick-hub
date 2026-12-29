/*
 * MDEC, o decodificador dos vídeos. Escrito a partir da documentação pública
 * (psx-spx). O quadro comprimido entra inteiro pelo DMA 0 e cada macrobloco é
 * decodificado quando a saída pede.
 */
#include "psx.h"

#define IN_MAX (sizeof(((PsxMdec *)0)->in) / 2)

static const uint8_t k_zigzag[64] = {
    0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,  12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6,  7,  14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63,
};

static inline int32_t s10(uint32_t v) { return (int32_t)(v << 22) >> 22; }

static uint32_t next(PsxMdec *m) { return m->in_pos < m->in_n ? m->in[m->in_pos++] : 0xFE00u; }

/* Um bloco de 8x8. false: acabaram os dados. */
static bool block(PsxMdec *m, const uint8_t *quant, int32_t out[64]) {
  int32_t co[64], tmp[64];
  memset(co, 0, sizeof(co));
  while (m->in_pos < m->in_n && m->in[m->in_pos] == 0xFE00u) m->in_pos++;
  if (m->in_pos >= m->in_n) return false;
  uint32_t n = next(m), qs = n >> 10;
  int k = 0;
  int32_t v = qs ? s10(n) * quant[0] : s10(n) * 2;
  for (;;) {
    v = v < -0x400 ? -0x400 : v > 0x3FF ? 0x3FF : v;
    co[qs ? k_zigzag[k] : k] = v;
    n = next(m);
    k += (int)(n >> 10) + 1;
    if (k > 63) break;
    v = qs ? (s10(n) * quant[k] * (int32_t)qs + 4) >> 3 : s10(n) * 2;
  }
  /* IDCT em duas passadas com a matriz enviada pelo jogo. */
  for (int x = 0; x < 8; x++)
    for (int y = 0; y < 8; y++) {
      int64_t sum = 0;
      for (int z = 0; z < 8; z++) sum += (int64_t)co[x + z * 8] * m->scale[y + z * 8];
      tmp[x + y * 8] = (int32_t)((sum + 0x8000) >> 16);
    }
  for (int y = 0; y < 8; y++)
    for (int x = 0; x < 8; x++) {
      int64_t sum = 0;
      for (int z = 0; z < 8; z++) sum += (int64_t)tmp[z + y * 8] * m->scale[x + z * 8];
      int32_t o = (int32_t)((sum + 0x8000) >> 16);
      out[x + y * 8] = o < -128 ? -128 : o > 127 ? 127 : o;
    }
  return true;
}

static uint8_t clamp8(int32_t v, bool is_signed) {
  v = v < -128 ? -128 : v > 127 ? 127 : v;
  return (uint8_t)(is_signed ? v : v + 128);
}

/* Decodifica o próximo macrobloco para out. */
static bool macroblock(PsxMdec *m) {
  int32_t cr[64], cb[64], yb[4][64];
  uint32_t depth = (m->cmd >> 27) & 3;
  bool is_signed = (m->cmd >> 26) & 1;
  uint8_t *o = (uint8_t *)m->out;
  m->out_pos = m->out_n = 0;
  if (depth < 2) { /* só luminância, 8x8 */
    if (!block(m, m->quant[0], yb[0])) return false;
    if (depth == 1) {
      for (int i = 0; i < 64; i++) o[i] = clamp8(yb[0][i], is_signed);
      m->out_n = 16;
    } else {
      for (int i = 0; i < 32; i++)
        o[i] = (uint8_t)((clamp8(yb[0][i * 2], is_signed) >> 4) | (clamp8(yb[0][i * 2 + 1], is_signed) & 0xF0));
      m->out_n = 8;
    }
    return true;
  }
  if (!block(m, m->quant[1], cr) || !block(m, m->quant[1], cb)) return false;
  for (int i = 0; i < 4; i++)
    if (!block(m, m->quant[0], yb[i])) return false;
  uint16_t bit15 = (m->cmd & (1u << 25)) ? 0x8000u : 0;
  for (int y = 0; y < 16; y++)
    for (int x = 0; x < 16; x++) {
      int c = x / 2 + (y / 2) * 8;
      int32_t l = yb[(y / 8) * 2 + x / 8][(x & 7) + (y & 7) * 8];
      uint8_t r = clamp8(l + ((cr[c] * 1436 + 512) >> 10), is_signed);
      uint8_t g = clamp8(l + ((cb[c] * -352 + cr[c] * -731 + 512) >> 10), is_signed);
      uint8_t b = clamp8(l + ((cb[c] * 1815 + 512) >> 10), is_signed);
      if (depth == 2) {
        uint8_t *d = o + (x + y * 16) * 3;
        d[0] = r;
        d[1] = g;
        d[2] = b;
      } else {
        uint16_t v = (uint16_t)((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10) | bit15);
        memcpy(o + (x + y * 16) * 2, &v, 2);
      }
    }
  m->out_n = depth == 2 ? 192 : 128;
  return true;
}

static void word_in(PsxMdec *m, uint32_t v) {
  if (!m->remain) {
    m->cmd = v;
    m->in_n = m->in_pos = 0;
    m->out_n = m->out_pos = 0;
    switch (v >> 29) {
      case 1: m->remain = v & 0xFFFFu; break;
      case 2: m->remain = (v & 1) ? 32 : 16; break;
      case 3: m->remain = 32; break;
      default: break;
    }
    return;
  }
  if (m->in_n + 2 <= IN_MAX) {
    m->in[m->in_n++] = (uint16_t)v;
    m->in[m->in_n++] = (uint16_t)(v >> 16);
  }
  if (--m->remain) return;
  if (m->cmd >> 29 == 2) {
    memcpy(m->quant[0], m->in, 64);
    if (m->cmd & 1) memcpy(m->quant[1], (const uint8_t *)m->in + 64, 64);
    m->in_n = 0;
  } else if (m->cmd >> 29 == 3) {
    memcpy(m->scale, m->in, 128);
    m->in_n = 0;
  }
}

static uint32_t word_out(PsxMdec *m) {
  if (m->out_pos >= m->out_n && !macroblock(m)) return 0;
  return m->out[m->out_pos++];
}

void psx_mdec_dma_in(Psx *p, uint32_t word) { word_in(&p->mdec, word); }
uint32_t psx_mdec_dma_out(Psx *p) { return word_out(&p->mdec); }

uint32_t psx_mdec_read(Psx *p, uint32_t reg) {
  PsxMdec *m = &p->mdec;
  if (!reg) return word_out(m);
  bool more = m->out_pos < m->out_n || (m->cmd >> 29 == 1 && m->in_pos < m->in_n);
  uint32_t s = (m->remain - 1) & 0xFFFFu;
  s |= ((m->cmd >> 25) & 15) << 23;
  if (!more) s |= 1u << 31;
  if (m->remain || more) s |= 1u << 29;
  if (m->dma_in && m->remain) s |= 1u << 28;
  if (m->dma_out && more) s |= 1u << 27;
  return s;
}

void psx_mdec_write(Psx *p, uint32_t reg, uint32_t v) {
  PsxMdec *m = &p->mdec;
  if (!reg) {
    word_in(m, v);
    return;
  }
  if (v & 0x80000000u) {
    m->cmd = m->remain = 0;
    m->in_n = m->in_pos = m->out_n = m->out_pos = 0;
  }
  m->dma_in = (v >> 30) & 1;
  m->dma_out = (v >> 29) & 1;
}

void psx_mdec_reset(Psx *p) { memset(&p->mdec, 0, sizeof(p->mdec)); }

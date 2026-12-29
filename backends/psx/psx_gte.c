/*
 * GTE, o coprocessador de geometria. Escrito a partir da documentação pública
 * do hardware (psx-spx). Os registradores ficam em gte_d e gte_c no formato em
 * que a CPU os lê; as contas usam 44 bits nos acumuladores, com os bits de
 * saturação no FLAG (controle 31).
 */
#include "psx.h"

#define D p->gte_d
#define C p->gte_c
#define FLAG p->gte_c[31]

static inline int32_t s16(uint32_t v) { return (int16_t)v; }
static inline int32_t lo16(uint32_t v) { return (int16_t)v; }
static inline int32_t hi16(uint32_t v) { return (int16_t)(v >> 16); }

/* Matriz m (0 rotação, 1 luz, 2 cor da luz), linha i, coluna j. */
static int32_t mat(const Psx *p, int m, int i, int j) {
  int n = i * 3 + j;
  uint32_t w = p->gte_c[m * 8 + n / 2];
  return (n & 1) ? hi16(w) : lo16(w);
}
static int32_t vec(const Psx *p, int v, int j) {
  if (v == 3) return s16(p->gte_d[9 + j]);
  if (j == 2) return s16(p->gte_d[v * 2 + 1]);
  return j ? hi16(p->gte_d[v * 2]) : lo16(p->gte_d[v * 2]);
}

static int64_t check_mac(Psx *p, int i, int64_t v) {
  if (v > 0x7FFFFFFFFFFLL) FLAG |= 1u << (31 - i);
  if (v < -0x80000000000LL) FLAG |= 1u << (28 - i);
  return (int64_t)((uint64_t)v << 20) >> 20; /* 44 bits com sinal */
}
static void set_ir(Psx *p, int i, int64_t v, bool lm) {
  int64_t min = lm ? 0 : -0x8000;
  if (v < min || v > 0x7FFF) {
    FLAG |= 1u << (25 - i);
    v = v < min ? min : 0x7FFF;
  }
  D[8 + i] = (uint32_t)(int32_t)v;
}
static void set_mac(Psx *p, int i, int64_t v, int sf) { D[24 + i] = (uint32_t)(v >> sf); }
static void set_mac0(Psx *p, int64_t v) {
  if (v > 0x7FFFFFFFLL) FLAG |= 1u << 16;
  if (v < -0x80000000LL) FLAG |= 1u << 15;
  D[24] = (uint32_t)v;
}
static void set_mac_ir(Psx *p, int i, int64_t v, int sf, bool lm) {
  set_mac(p, i, v, sf);
  set_ir(p, i, (int32_t)D[24 + i], lm);
}
static void set_ir0(Psx *p, int64_t v) {
  if (v < 0 || v > 0x1000) {
    FLAG |= 1u << 12;
    v = v < 0 ? 0 : 0x1000;
  }
  D[8] = (uint32_t)v;
}
static void push_z(Psx *p, int64_t v) {
  if (v < 0 || v > 0xFFFF) {
    FLAG |= 1u << 18;
    v = v < 0 ? 0 : 0xFFFF;
  }
  D[16] = D[17];
  D[17] = D[18];
  D[18] = D[19];
  D[19] = (uint32_t)v;
}
/* OTZ sai da conta inteira, antes de ela ser cortada em 32 bits no MAC0. */
static void average_z(Psx *p, int64_t v) {
  set_mac0(p, v);
  v >>= 12;
  if (v < 0 || v > 0xFFFF) {
    FLAG |= 1u << 18;
    v = v < 0 ? 0 : 0xFFFF;
  }
  D[7] = (uint32_t)v;
}
static void push_xy(Psx *p, int64_t x, int64_t y) {
  if (x < -0x400 || x > 0x3FF) {
    FLAG |= 1u << 14;
    x = x < -0x400 ? -0x400 : 0x3FF;
  }
  if (y < -0x400 || y > 0x3FF) {
    FLAG |= 1u << 13;
    y = y < -0x400 ? -0x400 : 0x3FF;
  }
  D[12] = D[13];
  D[13] = D[14];
  D[14] = ((uint32_t)y << 16) | ((uint32_t)x & 0xFFFFu);
}
static void push_rgb(Psx *p) {
  uint32_t out = D[6] & 0xFF000000u;
  for (int i = 0; i < 3; i++) {
    int32_t v = (int32_t)D[25 + i] >> 4;
    if (v < 0 || v > 0xFF) {
      FLAG |= 1u << (21 - i);
      v = v < 0 ? 0 : 0xFF;
    }
    out |= (uint32_t)v << (8 * i);
  }
  D[20] = D[21];
  D[21] = D[22];
  D[22] = out;
}

/* Divisão H / SZ3 do hardware (Newton-Raphson com tabela). */
static uint32_t divide(Psx *p, uint32_t h, uint32_t z) {
  static uint8_t table[257];
  if (!table[0]) {
    for (int i = 0; i <= 256; i++) {
      int v = (0x40000 / (i + 0x100) + 1) / 2 - 0x101;
      table[i] = (uint8_t)(v < 0 ? 0 : v);
    }
  }
  if (h >= z * 2) {
    FLAG |= 1u << 17;
    return 0x1FFFF;
  }
  int n = 0;
  while (!((z << n) & 0x8000u)) n++;
  uint64_t num = (uint64_t)h << n;
  uint32_t d = z << n;
  uint32_t u = table[(d - 0x7FC0u) >> 7] + 0x101u;
  d = (0x2000080u - d * u) >> 8;
  d = (0x0000080u + d * u) >> 8;
  uint64_t q = (num * d + 0x8000u) >> 16;
  return q > 0x1FFFF ? 0x1FFFF : (uint32_t)q;
}

static void rtp(Psx *p, int v, int sf, bool lm, bool last) {
  int64_t mac[4];
  for (int i = 1; i <= 3; i++) {
    int64_t t = (int64_t)(int32_t)C[4 + i] * 0x1000;
    for (int j = 0; j < 3; j++) t = check_mac(p, i, t + (int64_t)mat(p, 0, i - 1, j) * vec(p, v, j));
    mac[i] = t;
    set_mac(p, i, t, sf);
  }
  set_ir(p, 1, (int32_t)D[25], lm);
  set_ir(p, 2, (int32_t)D[26], lm);
  /* IR3 satura pelo valor sem o deslocamento de sf; o FLAG usa z >> 12. */
  {
    int32_t z = (int32_t)(mac[3] >> 12);
    int32_t m = (int32_t)D[27], min = lm ? 0 : -0x8000;
    if (z < -0x8000 || z > 0x7FFF) FLAG |= 1u << 22;
    D[11] = (uint32_t)(m < min ? min : m > 0x7FFF ? 0x7FFF : m);
  }
  push_z(p, mac[3] >> 12);
  int64_t q = divide(p, C[26] & 0xFFFFu, D[19]);
  int64_t x = q * s16(D[9]) + (int32_t)C[24];
  int64_t y = q * s16(D[10]) + (int32_t)C[25];
  set_mac0(p, x);
  set_mac0(p, y);
  push_xy(p, x >> 16, y >> 16);
  if (last) {
    int64_t d = q * s16(C[27]) + (int32_t)C[28];
    set_mac0(p, d);
    set_ir0(p, d >> 12);
  }
}

/* MAC = (T + M * V) >> sf. */
static void mul_mat_vec(Psx *p, int m, const int32_t v[3], int t_base, int sf, bool lm) {
  for (int i = 1; i <= 3; i++) {
    int64_t t = t_base >= 0 ? (int64_t)(int32_t)C[t_base + i - 1] * 0x1000 : 0;
    for (int j = 0; j < 3; j++) t = check_mac(p, i, t + (int64_t)mat(p, m, i - 1, j) * v[j]);
    set_mac_ir(p, i, t, sf, lm);
  }
}
static void light(Psx *p, int v, int sf, bool lm) {
  int32_t a[3] = {vec(p, v, 0), vec(p, v, 1), vec(p, v, 2)};
  mul_mat_vec(p, 1, a, -1, sf, lm);
}
static void light_color(Psx *p, int sf, bool lm) {
  int32_t a[3] = {s16(D[9]), s16(D[10]), s16(D[11])};
  mul_mat_vec(p, 2, a, 13, sf, lm);
}
/* MAC = entrada + (FC - entrada) * IR0. */
static void depth_cue(Psx *p, const int64_t in[3], int sf, bool lm) {
  for (int i = 1; i <= 3; i++) {
    int64_t d = check_mac(p, i, (int64_t)(int32_t)C[20 + i] * 0x1000 - in[i - 1]);
    set_mac_ir(p, i, d, sf, false);
  }
  for (int i = 1; i <= 3; i++) {
    int64_t v = check_mac(p, i, (int64_t)s16(D[8 + i]) * s16(D[8]) + in[i - 1]);
    set_mac_ir(p, i, v, sf, lm);
  }
}
static void color_times_ir(Psx *p, int64_t out[3]) {
  for (int i = 0; i < 3; i++) out[i] = (int64_t)((D[6] >> (8 * i)) & 0xFF) * s16(D[9 + i]) * 16;
}
static void set_all(Psx *p, const int64_t in[3], int sf, bool lm) {
  for (int i = 1; i <= 3; i++) set_mac_ir(p, i, in[i - 1], sf, lm);
}

static void mvmva(Psx *p, uint32_t op, int sf, bool lm) {
  int mx = (op >> 17) & 3, v = (op >> 15) & 3, cv = (op >> 13) & 3;
  int32_t a[3] = {vec(p, v, 0), vec(p, v, 1), vec(p, v, 2)};
  int32_t m[3][3];
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 3; j++) {
      if (mx < 3) {
        m[i][j] = mat(p, mx, i, j);
      } else { /* matriz inválida: valores do hardware */
        int32_t r = (int32_t)(D[6] & 0xFF) << 4;
        m[i][j] = i == 0 ? (j == 0 ? -r : j == 1 ? r : s16(D[8])) : i == 1 ? mat(p, 0, 0, 2) : mat(p, 0, 1, 1);
      }
    }
  static const int base[4] = {5, 13, 21, -1};
  for (int i = 1; i <= 3; i++) {
    int64_t t = base[cv] >= 0 ? (int64_t)(int32_t)C[base[cv] + i - 1] * 0x1000 : 0;
    if (cv == 2) {
      /* Defeito do hardware com a cor distante: o primeiro produto só mexe
       * no FLAG. */
      int64_t f = check_mac(p, i, t + (int64_t)m[i - 1][0] * a[0]);
      set_ir(p, i, f >> sf, false);
      t = 0;
      for (int j = 1; j < 3; j++) t = check_mac(p, i, t + (int64_t)m[i - 1][j] * a[j]);
    } else {
      for (int j = 0; j < 3; j++) t = check_mac(p, i, t + (int64_t)m[i - 1][j] * a[j]);
    }
    set_mac_ir(p, i, t, sf, lm);
  }
}

void psx_gte_command(Psx *p, uint32_t op) {
  int sf = (op & (1u << 19)) ? 12 : 0;
  bool lm = (op >> 10) & 1;
  int64_t t[3];
  FLAG = 0;
  switch (op & 63) {
    case 0x01: rtp(p, 0, sf, lm, true); break;
    case 0x30:
      rtp(p, 0, sf, lm, false);
      rtp(p, 1, sf, lm, false);
      rtp(p, 2, sf, lm, true);
      break;
    case 0x06: { /* NCLIP */
      int64_t x0 = lo16(D[12]), y0 = hi16(D[12]), x1 = lo16(D[13]), y1 = hi16(D[13]), x2 = lo16(D[14]), y2 = hi16(D[14]);
      set_mac0(p, x0 * y1 + x1 * y2 + x2 * y0 - x0 * y2 - x1 * y0 - x2 * y1);
      break;
    }
    case 0x0C: { /* OP */
      int64_t d1 = mat(p, 0, 0, 0), d2 = mat(p, 0, 1, 1), d3 = mat(p, 0, 2, 2);
      int64_t i1 = s16(D[9]), i2 = s16(D[10]), i3 = s16(D[11]);
      t[0] = i3 * d2 - i2 * d3;
      t[1] = i1 * d3 - i3 * d1;
      t[2] = i2 * d1 - i1 * d2;
      set_all(p, t, sf, lm);
      break;
    }
    case 0x10: /* DPCS */
      for (int i = 0; i < 3; i++) t[i] = (int64_t)((D[6] >> (8 * i)) & 0xFF) << 16;
      depth_cue(p, t, sf, lm);
      push_rgb(p);
      break;
    case 0x2A: /* DPCT */
      for (int n = 0; n < 3; n++) {
        for (int i = 0; i < 3; i++) t[i] = (int64_t)((D[20] >> (8 * i)) & 0xFF) << 16;
        depth_cue(p, t, sf, lm);
        push_rgb(p);
      }
      break;
    case 0x11: /* INTPL */
      for (int i = 0; i < 3; i++) t[i] = (int64_t)s16(D[9 + i]) * 0x1000;
      depth_cue(p, t, sf, lm);
      push_rgb(p);
      break;
    case 0x29: /* DCPL */
      color_times_ir(p, t);
      depth_cue(p, t, sf, lm);
      push_rgb(p);
      break;
    case 0x12: mvmva(p, op, sf, lm); break;
    case 0x13: /* NCDS */
    case 0x16: /* NCDT */
      for (int v = 0; v < ((op & 63) == 0x16 ? 3 : 1); v++) {
        light(p, v, sf, lm);
        light_color(p, sf, lm);
        color_times_ir(p, t);
        depth_cue(p, t, sf, lm);
        push_rgb(p);
      }
      break;
    case 0x14: /* CDP */
      light_color(p, sf, lm);
      color_times_ir(p, t);
      depth_cue(p, t, sf, lm);
      push_rgb(p);
      break;
    case 0x1B: /* NCCS */
    case 0x3F: /* NCCT */
      for (int v = 0; v < ((op & 63) == 0x3F ? 3 : 1); v++) {
        light(p, v, sf, lm);
        light_color(p, sf, lm);
        color_times_ir(p, t);
        set_all(p, t, sf, lm);
        push_rgb(p);
      }
      break;
    case 0x1C: /* CC */
      light_color(p, sf, lm);
      color_times_ir(p, t);
      set_all(p, t, sf, lm);
      push_rgb(p);
      break;
    case 0x1E: /* NCS */
    case 0x20: /* NCT */
      for (int v = 0; v < ((op & 63) == 0x20 ? 3 : 1); v++) {
        light(p, v, sf, lm);
        light_color(p, sf, lm);
        push_rgb(p);
      }
      break;
    case 0x28: /* SQR */
      for (int i = 0; i < 3; i++) t[i] = (int64_t)s16(D[9 + i]) * s16(D[9 + i]);
      set_all(p, t, sf, lm);
      break;
    case 0x2D: /* AVSZ3 */
      average_z(p, (int64_t)s16(C[29]) * (D[17] + D[18] + D[19]));
      break;
    case 0x2E: /* AVSZ4 */
      average_z(p, (int64_t)s16(C[30]) * (D[16] + D[17] + D[18] + D[19]));
      break;
    case 0x3D: /* GPF */
      for (int i = 0; i < 3; i++) t[i] = (int64_t)s16(D[8]) * s16(D[9 + i]);
      set_all(p, t, sf, lm);
      push_rgb(p);
      break;
    case 0x3E: /* GPL */
      for (int i = 0; i < 3; i++)
        t[i] = check_mac(p, i + 1, ((int64_t)(int32_t)D[25 + i] << sf) + (int64_t)s16(D[8]) * s16(D[9 + i]));
      set_all(p, t, sf, lm);
      push_rgb(p);
      break;
    default: break;
  }
  if (FLAG & 0x7F87E000u) FLAG |= 0x80000000u;
}

uint32_t psx_gte_read_data(Psx *p, uint32_t n) {
  switch (n) {
    case 1: case 3: case 5: case 8: case 9: case 10: case 11: return (uint32_t)s16(D[n]);
    case 7: case 16: case 17: case 18: case 19: return D[n] & 0xFFFFu;
    case 15: return D[14];
    case 28: case 29: {
      uint32_t out = 0;
      for (int i = 0; i < 3; i++) {
        int32_t v = s16(D[9 + i]) >> 7;
        v = v < 0 ? 0 : v > 31 ? 31 : v;
        out |= (uint32_t)v << (5 * i);
      }
      return out;
    }
    case 31: {
      uint32_t v = D[30], c = 0;
      if (v & 0x80000000u) v = ~v;
      while (c < 32 && !(v & 0x80000000u)) {
        v <<= 1;
        c++;
      }
      return c;
    }
    default: return D[n];
  }
}

void psx_gte_write_data(Psx *p, uint32_t n, uint32_t v) {
  switch (n) {
    case 15:
      D[12] = D[13];
      D[13] = D[14];
      D[14] = v;
      break;
    case 28:
      D[28] = v & 0x7FFFu;
      for (int i = 0; i < 3; i++) D[9 + i] = ((v >> (5 * i)) & 31) << 7;
      break;
    case 29: case 31: break;
    case 7: case 16: case 17: case 18: case 19: D[n] = v & 0xFFFFu; break; /* OTZ e SZ só têm 16 bits */
    default: D[n] = v; break;
  }
}

uint32_t psx_gte_read_ctrl(Psx *p, uint32_t n) {
  switch (n) {
    case 4: case 12: case 20: case 26: case 27: case 29: case 30: return (uint32_t)s16(C[n]);
    default: return C[n];
  }
}

void psx_gte_write_ctrl(Psx *p, uint32_t n, uint32_t v) {
  if (n == 31) {
    v &= 0x7FFFF000u;
    if (v & 0x7F87E000u) v |= 0x80000000u;
  }
  C[n] = v;
}

/*
 * SPU: 24 vozes ADPCM com envelope, ruído, modulação de tom, reverberação e a
 * entrada do CD. Escrito a partir da documentação pública (psx-spx).
 *
 * As amostras são geradas em lotes: psx_spu_sync alcança o ciclo atual, antes
 * de cada escrita nos registradores e num evento periódico.
 */
#include "psx.h"
#include "psx_spu_gauss.h"

/* Registradores, em meias palavras a partir de 1F801C00. */
enum {
  R_MAIN_L = 0xC0, R_MAIN_R, R_REV_L, R_REV_R, R_KON, R_KON2, R_KOFF, R_KOFF2, R_PMON, R_PMON2, R_NON, R_NON2,
  R_EON, R_EON2, R_ENDX, R_ENDX2, R_MBASE = 0xD1, R_IRQ_ADDR, R_ADDR, R_FIFO, R_CNT, R_DTC, R_STAT, R_CD_L, R_CD_R,
  R_REVERB = 0xE0, R_CUR_VOL = 0x100,
};
enum { ENV_OFF, ENV_ATTACK, ENV_DECAY, ENV_SUSTAIN, ENV_RELEASE };

#define SPU_BATCH 32u /* amostras por evento */

static inline int32_t clamp16(int32_t v) { return v < -0x8000 ? -0x8000 : v > 0x7FFF ? 0x7FFF : v; }
static inline uint32_t reg32(const PsxSpu *s, int r) { return s->regs[r] | ((uint32_t)s->regs[r + 1] << 16); }

static void irq_check(Psx *p, uint32_t halfword) {
  PsxSpu *s = &p->spu;
  if ((s->regs[R_CNT] & 0x40) && !s->irq_flag && (halfword & ~7u) == ((uint32_t)s->regs[R_IRQ_ADDR] * 4 & ~7u)) {
    s->irq_flag = true;
    psx_irq_raise(p, PSX_IRQ_SPU);
  }
}

/* Um passo do envelope (e do volume que desliza): devolve o nível novo. */
static int32_t envelope(int32_t level, uint32_t *counter, uint32_t shift, uint32_t step_bits, bool decrease, bool exponential) {
  int32_t step = decrease ? -8 + (int32_t)step_bits : 7 - (int32_t)step_bits;
  uint32_t inc = shift > 11 ? 0x8000u >> (shift - 11) : 0x8000u;
  if (shift < 11) step *= 1 << (11 - shift);
  if (exponential && !decrease && level > 0x6000) {
    if (shift < 10) step /= 4;
    else if (shift >= 11) inc /= 4;
    else {
      step /= 4;
      inc /= 4;
    }
  }
  if (exponential && decrease) step = (step * level) >> 15;
  if (!inc && !(shift == 31 && step_bits == 3)) inc = 1;
  *counter += inc;
  if (*counter & 0x8000u) {
    *counter = 0;
    level += step;
    level = level < 0 ? 0 : level > 0x7FFF ? 0x7FFF : level;
  }
  return level;
}

static void voice_envelope(PsxSpu *s, int n) {
  PsxVoice *v = &s->voice[n];
  uint32_t lo = s->regs[n * 8 + 4], hi = s->regs[n * 8 + 5];
  int32_t sustain = (int32_t)((lo & 15) + 1) * 0x800;
  switch (v->phase) {
    case ENV_ATTACK:
      v->level = envelope(v->level, &v->env_counter, (lo >> 10) & 31, (lo >> 8) & 3, false, lo >> 15);
      if (v->level >= 0x7FFF) {
        v->phase = ENV_DECAY;
        v->env_counter = 0;
      }
      break;
    case ENV_DECAY:
      v->level = envelope(v->level, &v->env_counter, (lo >> 4) & 15, 0, true, true);
      if (v->level <= sustain) {
        v->phase = ENV_SUSTAIN;
        v->env_counter = 0;
      }
      break;
    case ENV_SUSTAIN:
      v->level = envelope(v->level, &v->env_counter, (hi >> 8) & 31, (hi >> 6) & 3, (hi >> 14) & 1, hi >> 15);
      break;
    case ENV_RELEASE:
      v->level = envelope(v->level, &v->env_counter, hi & 31, 0, true, (hi >> 5) & 1);
      if (v->level <= 0) {
        v->phase = ENV_OFF;
        v->on = false;
      }
      break;
    default: break;
  }
  s->regs[n * 8 + 6] = (uint16_t)v->level;
}

static int32_t volume(uint16_t reg, int32_t *cur, uint32_t *counter) {
  if (!(reg & 0x8000u)) {
    *cur = (int16_t)(reg << 1);
    return *cur;
  }
  bool negative = reg & 0x1000u;
  int32_t level = *cur < 0 ? -*cur : *cur;
  if (level > 0x7FFF) level = 0x7FFF;
  level = envelope(level, counter, (reg >> 2) & 31, reg & 3, (reg >> 13) & 1, (reg >> 14) & 1);
  *cur = negative ? -level : level;
  return *cur;
}

static void voice_block(Psx *p, int n) {
  static const int32_t f0[5] = {0, 60, 115, 98, 122}, f1[5] = {0, 0, -52, -55, -60};
  PsxSpu *s = &p->spu;
  PsxVoice *v = &s->voice[n];
  uint32_t hw = (v->addr >> 1) & 0x3FFFFu;
  irq_check(p, hw);
  uint32_t head = p->spu_ram[hw], shift = head & 15, filter = (head >> 4) & 7;
  v->flags = (uint8_t)(head >> 8);
  if (shift > 12) shift = 9;
  if (filter > 4) filter = 4;
  if ((v->flags & 4) && !v->repeat_set) {
    v->repeat = v->addr;
    s->regs[n * 8 + 7] = (uint16_t)(v->addr >> 3);
  }
  memcpy(v->last, v->samples + 25, sizeof(v->last));
  for (int i = 0; i < 28; i++) {
    uint32_t w = p->spu_ram[(hw + 1 + (uint32_t)i / 4) & 0x3FFFFu];
    int32_t t = (int16_t)(((w >> ((i & 3) * 4)) & 15) << 12) >> shift;
    t = clamp16(t + ((v->hist[0] * f0[filter] + v->hist[1] * f1[filter] + 32) >> 6));
    v->hist[1] = v->hist[0];
    v->hist[0] = v->samples[i] = (int16_t)t;
  }
  v->loaded = true;
}

static int32_t voice_sample(Psx *p, int n, int32_t noise) {
  PsxSpu *s = &p->spu;
  PsxVoice *v = &s->voice[n];
  if (!v->on) {
    v->out = 0;
    return 0;
  }
  if (!v->loaded) voice_block(p, n);
  int32_t i = (int32_t)(v->counter >> 12), g = (int32_t)((v->counter >> 4) & 255);
#define AT(k) ((k) >= 0 ? v->samples[k] : v->last[3 + (k)])
  int32_t out = (k_gauss[0xFF - g] * AT(i - 3)) >> 15;
  out += (k_gauss[0x1FF - g] * AT(i - 2)) >> 15;
  out += (k_gauss[0x100 + g] * AT(i - 1)) >> 15;
  out += (k_gauss[g] * AT(i)) >> 15;
#undef AT
  if (reg32(s, R_NON) >> n & 1) out = noise;
  out = (out * v->level) >> 15;
  uint32_t step = s->regs[n * 8 + 2];
  if (n > 0 && (reg32(s, R_PMON) >> n & 1)) {
    int32_t factor = s->voice[n - 1].out + 0x8000;
    step = (uint32_t)(((int32_t)(int16_t)step * factor) >> 15) & 0xFFFFu;
  }
  if (step > 0x3FFF) step = 0x4000;
  v->out = (int16_t)out;
  voice_envelope(s, n);
  v->counter += step;
  if (v->counter >= 28u << 12) {
    v->counter -= 28u << 12;
    v->loaded = false;
    if (v->flags & 1) {
      s->endx |= 1u << n;
      v->addr = v->repeat;
      if (!(v->flags & 2) && !(reg32(s, R_NON) >> n & 1)) {
        v->on = false;
        v->phase = ENV_OFF;
        v->level = 0;
        s->regs[n * 8 + 6] = 0;
      }
    } else {
      v->addr = (v->addr + 16) & 0x7FFFFu;
    }
  }
  return out;
}

static void key_on(PsxSpu *s, int n) {
  PsxVoice *v = &s->voice[n];
  v->addr = (uint32_t)s->regs[n * 8 + 3] << 3;
  v->repeat = v->addr;
  v->repeat_set = false;
  v->counter = 0;
  v->hist[0] = v->hist[1] = 0;
  memset(v->samples, 0, sizeof(v->samples));
  v->loaded = false;
  v->on = true;
  v->phase = ENV_ATTACK;
  v->level = 0;
  v->env_counter = 0;
  s->endx &= ~(1u << n);
}

/* --- reverberação (22.050 Hz) --------------------------------------------------- */

static uint32_t rev_at(const PsxSpu *s, int32_t off) {
  uint32_t base = (uint32_t)s->regs[R_MBASE] << 2, size = 0x40000u - base;
  int64_t rel = ((int64_t)s->reverb_addr - base + off) % size;
  if (rel < 0) rel += size;
  return base + (uint32_t)rel;
}
static void reverb(Psx *p, int32_t in_l, int32_t in_r) {
  PsxSpu *s = &p->spu;
  const uint16_t *r = &s->regs[R_REVERB];
#define V(i) ((int32_t)(int16_t)r[i])
#define M(i) ((int32_t)r[i] * 4)
#define RD(off) ((int32_t)(int16_t)p->spu_ram[rev_at(s, off)])
  bool write = s->regs[R_CNT] & 0x80;
#define WR(off, v) \
  do {             \
    if (write) p->spu_ram[rev_at(s, off)] = (uint16_t)clamp16(v); \
  } while (0)
  int32_t lin = (in_l * V(0x1E)) >> 15, rin = (in_r * V(0x1F)) >> 15;
  int32_t iir = V(2), wall = V(7), a1 = V(8), a2 = V(9);
  int32_t x, out[2];
  static const uint8_t same[2] = {0x0A, 0x0B}, dsame[2] = {0x10, 0x11}, diff[2] = {0x12, 0x13}, ddiff[2] = {0x19, 0x18};
  static const uint8_t comb[2][4] = {{0x0C, 0x0E, 0x14, 0x16}, {0x0D, 0x0F, 0x15, 0x17}};
  static const uint8_t apf1[2] = {0x1A, 0x1B}, apf2[2] = {0x1C, 0x1D};
  for (int c = 0; c < 2; c++) {
    int32_t in = c ? rin : lin, prev = RD(M(same[c]) - 1);
    x = clamp16(in + ((RD(M(dsame[c])) * wall) >> 15) - prev);
    WR(M(same[c]), ((x * iir) >> 15) + prev);
  }
  for (int c = 0; c < 2; c++) {
    int32_t in = c ? rin : lin, prev = RD(M(diff[c]) - 1);
    x = clamp16(in + ((RD(M(ddiff[c])) * wall) >> 15) - prev);
    WR(M(diff[c]), ((x * iir) >> 15) + prev);
  }
  for (int c = 0; c < 2; c++) {
    int64_t sum = 0;
    for (int k = 0; k < 4; k++) sum += (int64_t)V(3 + k) * RD(M(comb[c][k]));
    int32_t v = clamp16((int32_t)(sum >> 15));
    int32_t d = RD(M(apf1[c]) - M(0));
    v = clamp16(v - ((a1 * d) >> 15));
    WR(M(apf1[c]), v);
    v = clamp16(((v * a1) >> 15) + d);
    d = RD(M(apf2[c]) - M(1));
    v = clamp16(v - ((a2 * d) >> 15));
    WR(M(apf2[c]), v);
    out[c] = clamp16(((v * a2) >> 15) + d);
  }
#undef V
#undef M
#undef RD
#undef WR
  s->reverb_out[0] = (out[0] * (int16_t)s->regs[R_REV_L]) >> 15;
  s->reverb_out[1] = (out[1] * (int16_t)s->regs[R_REV_R]) >> 15;
  s->reverb_addr = rev_at(s, 1);
}

/* --- mistura ------------------------------------------------------------------------ */

static void noise_step(PsxSpu *s) {
  uint32_t shift = (s->regs[R_CNT] >> 10) & 15, step = ((s->regs[R_CNT] >> 8) & 3) + 4;
  s->noise_counter += step;
  uint32_t period = 0x20000u >> shift;
  if (s->noise_counter < period) return;
  s->noise_counter %= period ? period : 1;
  uint32_t l = (uint16_t)s->noise_level;
  uint32_t parity = ((l >> 15) ^ (l >> 12) ^ (l >> 11) ^ (l >> 10) ^ 1) & 1;
  s->noise_level = (int16_t)((l << 1) | parity);
}

static void capture(Psx *p, uint32_t base, int32_t v) {
  uint32_t at = base + p->spu.capture_pos;
  p->spu_ram[at] = (uint16_t)clamp16(v);
  irq_check(p, at);
}

static void sample(Psx *p) {
  PsxSpu *s = &p->spu;
  int32_t l = 0, r = 0, rl = 0, rr = 0, cl = 0, cr = 0;
  uint32_t eon = reg32(s, R_EON);
  uint16_t cnt = s->regs[R_CNT];
  noise_step(s);
  for (int n = 0; n < 24; n++) {
    PsxVoice *v = &s->voice[n];
    int32_t o = voice_sample(p, n, s->noise_level);
    int32_t vl = volume(s->regs[n * 8], &v->vol[0], &v->vol_counter[0]);
    int32_t vr = volume(s->regs[n * 8 + 1], &v->vol[1], &v->vol_counter[1]);
    if (!o) continue;
    int32_t ol = (o * vl) >> 15, or_ = (o * vr) >> 15;
    l += ol;
    r += or_;
    if (eon >> n & 1) {
      rl += ol;
      rr += or_;
    }
  }
  psx_cd_audio(p, &cl, &cr);
  capture(p, 0x000, cl);
  capture(p, 0x200, cr);
  capture(p, 0x400, s->voice[1].out);
  capture(p, 0x600, s->voice[3].out);
  s->capture_pos = (s->capture_pos + 1) & 0x1FFu;
  if (cnt & 1) {
    cl = (cl * (int16_t)s->regs[R_CD_L]) >> 15;
    cr = (cr * (int16_t)s->regs[R_CD_R]) >> 15;
    l += cl;
    r += cr;
    if (cnt & 4) {
      rl += cl;
      rr += cr;
    }
  }
  /* A reverberação roda na metade da taxa: média de duas amostras na entrada. */
  if (s->reverb_phase) reverb(p, clamp16((s->reverb_in[0] + clamp16(rl)) / 2), clamp16((s->reverb_in[1] + clamp16(rr)) / 2));
  s->reverb_in[0] = clamp16(rl);
  s->reverb_in[1] = clamp16(rr);
  s->reverb_phase = !s->reverb_phase;
  if (!(cnt & 0x4000)) l = r = 0; /* mudo: as vozes param de sair, a reverberação não */
  l = clamp16(l + s->reverb_out[0]);
  r = clamp16(r + s->reverb_out[1]);
  l = (l * volume(s->regs[R_MAIN_L], &s->main_vol[0], &s->main_vol_counter[0])) >> 15;
  r = (r * volume(s->regs[R_MAIN_R], &s->main_vol[1], &s->main_vol_counter[1])) >> 15;
  if (p->host.audio_frames < (int)(sizeof(p->host.audio) / sizeof(p->host.audio[0]) / 2)) {
    int16_t *o = p->host.audio + 2 * p->host.audio_frames++;
    o[0] = (int16_t)clamp16(l);
    o[1] = (int16_t)clamp16(r);
  }
}

void psx_spu_sync(Psx *p) {
  PsxSpu *s = &p->spu;
  while (s->next_sample <= p->cycles) {
    s->next_sample += PSX_SPU_CYCLES;
    sample(p);
  }
  if (p->ev_time[PSX_EV_SPU] <= p->cycles || p->ev_time[PSX_EV_SPU] == UINT64_MAX)
    psx_event_set(p, PSX_EV_SPU, s->next_sample + SPU_BATCH * PSX_SPU_CYCLES);
}

void psx_spu_reset(Psx *p) {
  memset(&p->spu, 0, sizeof(p->spu));
  p->spu.noise_level = 1;
  p->spu.next_sample = PSX_SPU_CYCLES;
  psx_event_set(p, PSX_EV_SPU, SPU_BATCH * PSX_SPU_CYCLES);
}

/* --- registradores -------------------------------------------------------------------- */

static void ram_write(Psx *p, uint16_t v) {
  irq_check(p, p->spu.transfer_addr);
  p->spu_ram[p->spu.transfer_addr] = v;
  p->spu.transfer_addr = (p->spu.transfer_addr + 1) & 0x3FFFFu;
}

uint32_t psx_spu_read(Psx *p, uint32_t reg) {
  PsxSpu *s = &p->spu;
  psx_spu_sync(p);
  if (reg >= 0x140) return 0;
  switch (reg) {
    case R_ENDX: return s->endx & 0xFFFFu;
    case R_ENDX2: return s->endx >> 16;
    case R_STAT: {
      uint32_t v = s->regs[R_CNT] & 0x3Fu;
      if (s->irq_flag) v |= 0x40;
      if (v & 0x20) v |= 0x80;
      if ((v & 0x30) == 0x20) v |= 0x100;
      if ((v & 0x30) == 0x30) v |= 0x200;
      if (s->capture_pos >= 0x100) v |= 0x800;
      return v;
    }
    case 0xDC: return (uint16_t)s->main_vol[0];
    case 0xDD: return (uint16_t)s->main_vol[1];
    default: break;
  }
  if (reg >= R_CUR_VOL && reg < R_CUR_VOL + 48) return (uint16_t)s->voice[(reg - R_CUR_VOL) / 2].vol[reg & 1];
  return s->regs[reg];
}

void psx_spu_write(Psx *p, uint32_t reg, uint32_t v) {
  PsxSpu *s = &p->spu;
  if (reg >= 0x140) return;
  psx_spu_sync(p);
  s->regs[reg] = (uint16_t)v;
  if (reg < 0xC0) {
    PsxVoice *vc = &s->voice[reg / 8];
    if ((reg & 7) == 6) vc->level = (int16_t)v;
    if ((reg & 7) == 7) {
      vc->repeat = v << 3;
      vc->repeat_set = true;
    }
    return;
  }
  switch (reg) {
    case R_KON:
    case R_KON2:
      for (int i = 0; i < 16; i++)
        if ((v >> i & 1) && i + (reg == R_KON2 ? 16 : 0) < 24) key_on(s, i + (reg == R_KON2 ? 16 : 0));
      break;
    case R_KOFF:
    case R_KOFF2:
      for (int i = 0; i < 16; i++) {
        int n = i + (reg == R_KOFF2 ? 16 : 0);
        if ((v >> i & 1) && n < 24 && s->voice[n].on) {
          s->voice[n].phase = ENV_RELEASE;
          s->voice[n].env_counter = 0;
        }
      }
      break;
    case R_MBASE: s->reverb_addr = (v << 2) & 0x3FFFFu; break;
    case R_ADDR: s->transfer_addr = (v << 2) & 0x3FFFFu; break;
    case R_FIFO: ram_write(p, (uint16_t)v); break;
    case R_CNT:
      if (!(v & 0x40)) s->irq_flag = false;
      break;
    default: break;
  }
}

void psx_spu_dma(Psx *p, uint32_t *words, uint32_t n, bool to_spu) {
  psx_spu_sync(p);
  for (uint32_t i = 0; i < n; i++) {
    if (to_spu) {
      ram_write(p, (uint16_t)words[i]);
      ram_write(p, (uint16_t)(words[i] >> 16));
    } else {
      uint32_t a = p->spu.transfer_addr;
      words[i] = p->spu_ram[a] | ((uint32_t)p->spu_ram[(a + 1) & 0x3FFFFu] << 16);
      p->spu.transfer_addr = (a + 2) & 0x3FFFFu;
    }
  }
}

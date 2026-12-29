/*
 * CD-ROM: comandos, leitura de setores e XA-ADPCM (a música do jogo). Escrito a
 * partir da documentação pública (psx-spx).
 *
 * Cada comando responde com uma ou duas interrupções, que saem uma por vez: a
 * seguinte espera o jogo reconhecer a anterior. Os setores chegam no ritmo do
 * leitor (75 ou 150 por segundo); os de som vão direto para o anel de
 * amostras, sem interrupção.
 */
#include "psx.h"

#define SECTOR_CYCLES (PSX_CPU_HZ / 75u)
#define ACK_CYCLES 50401u
#define NEXT_CYCLES 4000u /* da confirmação até a interrupção seguinte */

enum { MODE_SPEED = 0x80, MODE_XA = 0x40, MODE_RAW = 0x20, MODE_FILTER = 0x08 };

static uint8_t bcd(uint32_t v) { return (uint8_t)(((v / 10) << 4) | (v % 10)); }
static uint32_t unbcd(uint8_t v) { return (uint32_t)(v >> 4) * 10 + (v & 15); }

static uint8_t stat(const PsxCd *c) {
  uint8_t s = c->motor ? 0x02 : 0;
  if (c->seeking) s |= 0x40;
  else if (c->reading) s |= 0x20;
  return s;
}

static void deliver_irq(Psx *p, uint8_t irq, const uint8_t *data, uint8_t n) {
  PsxCd *c = &p->cd;
  c->iflag = (uint8_t)((c->iflag & ~7) | irq);
  memcpy(c->resp, data, n);
  c->resp_n = n;
  c->resp_pos = 0;
  if (p->host.log_cd && irq != 1) psx_log(p, "cd: INT%d %02X (%d bytes)", irq, n ? data[0] : 0, n);
  if (c->iflag & c->ie & 0x1F) psx_irq_raise(p, PSX_IRQ_CD);
}

static void schedule(Psx *p, uint32_t delay) {
  if (p->ev_time[PSX_EV_CD] == UINT64_MAX) psx_event_set(p, PSX_EV_CD, p->cycles + delay);
}
static void respond(Psx *p, uint8_t irq, const uint8_t *data, uint8_t n, uint32_t delay) {
  PsxCd *c = &p->cd;
  if (c->queue_n == 4) return;
  c->queue[c->queue_n].irq = irq;
  c->queue[c->queue_n].n = n;
  c->queue[c->queue_n].delay = delay;
  memcpy(c->queue[c->queue_n].data, data, n);
  c->queue_n++;
  if (c->queue_n == 1 && !(c->iflag & 7)) schedule(p, delay);
}
static void respond_stat(Psx *p, uint8_t irq, uint32_t delay) {
  uint8_t s = stat(&p->cd);
  respond(p, irq, &s, 1, delay);
}

void psx_cd_event(Psx *p) {
  PsxCd *c = &p->cd;
  if (c->iflag & 7) return; /* volta quando o jogo confirmar */
  if (c->queue_n) {
    uint8_t irq = c->queue[0].irq, n = c->queue[0].n, data[16];
    memcpy(data, c->queue[0].data, sizeof(data));
    c->queue_n--;
    memmove(&c->queue[0], &c->queue[1], sizeof(c->queue[0]) * c->queue_n);
    deliver_irq(p, irq, data, n);
  } else if (c->sector_ready) {
    uint8_t s = stat(c);
    c->sector_ready = false;
    memcpy(c->sector, c->incoming, sizeof(c->sector));
    deliver_irq(p, 1, &s, 1);
  }
}

/* --- XA-ADPCM ------------------------------------------------------------------- */

static void xa_push(PsxCd *c, int32_t l, int32_t r) {
  if (c->xa_count == PSX_XA_RING) return;
  uint32_t at = (c->xa_head + c->xa_count++) % PSX_XA_RING;
  c->xa_ring[at][0] = (int16_t)(l < -32768 ? -32768 : l > 32767 ? 32767 : l);
  c->xa_ring[at][1] = (int16_t)(r < -32768 ? -32768 : r > 32767 ? 32767 : r);
}
/* Uma amostra na taxa do disco vira 7/6 (37.800 Hz) ou 7/3 (18.900 Hz)
 * amostras a 44.100 Hz, por interpolação cúbica. phase: posição em 1/7. Tudo em
 * inteiros: em ponto flutuante, o arm64 e o x86 arredondavam diferente. */
static void xa_resample(PsxCd *c, int16_t l, int16_t r, bool half) {
  uint32_t step = half ? 3 : 6;
  while (c->xa_phase < 7) {
    const int32_t t = (int32_t)c->xa_phase, next[2] = {l, r};
    int32_t out[2];
    for (int k = 0; k < 2; k++) {
      int32_t a = c->xa_last[k][0], b = c->xa_last[k][1], d = c->xa_last[k][2], e = next[k];
      int32_t c1 = d - a, c2 = 2 * a - 5 * b + 4 * d - e, c3 = e - a + 3 * (b - d); /* o dobro de cada um */
      out[k] = (((c3 * t + c2 * 7) * t + c1 * 49) * t + b * 686) / 686; /* 2 x 7³; cabe em 28 bits */
    }
    xa_push(c, out[0], out[1]);
    c->xa_phase += step;
  }
  c->xa_phase -= 7;
  for (int k = 0; k < 2; k++) {
    c->xa_last[k][0] = c->xa_last[k][1];
    c->xa_last[k][1] = c->xa_last[k][2];
  }
  c->xa_last[0][2] = l;
  c->xa_last[1][2] = r;
}

static void xa_unit(PsxCd *c, const uint8_t *g, int unit, bool bits8, int ch, int16_t out[28]) {
  static const int32_t f0[4] = {0, 60, 115, 98}, f1[4] = {0, 0, -52, -55};
  uint32_t head = g[4 + unit], shift = head & 15, f = (head >> 4) & 3;
  if (shift > 12) shift = 9;
  for (int i = 0; i < 28; i++) {
    int32_t t;
    if (bits8) t = (int16_t)(g[16 + i * 4 + unit] << 8) >> shift;
    else t = (int16_t)(((g[16 + i * 4 + unit / 2] >> ((unit & 1) * 4)) & 15) << 12) >> shift;
    t += (c->xa_hist[ch][0] * f0[f] + c->xa_hist[ch][1] * f1[f] + 32) >> 6;
    t = t < -32768 ? -32768 : t > 32767 ? 32767 : t;
    c->xa_hist[ch][1] = c->xa_hist[ch][0];
    c->xa_hist[ch][0] = t;
    out[i] = (int16_t)t;
  }
}

static void xa_sector(PsxCd *c, const uint8_t *s) {
  uint8_t coding = s[19];
  bool stereo = coding & 1, half = (coding >> 2) & 1, bits8 = (coding >> 4) & 1;
  int units = bits8 ? 4 : 8;
  for (int g = 0; g < 18; g++) {
    const uint8_t *grp = s + 24 + g * 128;
    int16_t a[28], b[28];
    if (stereo) {
      for (int u = 0; u < units; u += 2) {
        xa_unit(c, grp, u, bits8, 0, a);
        xa_unit(c, grp, u + 1, bits8, 1, b);
        for (int i = 0; i < 28; i++) xa_resample(c, a[i], b[i], half);
      }
    } else {
      for (int u = 0; u < units; u++) {
        xa_unit(c, grp, u, bits8, 0, a);
        for (int i = 0; i < 28; i++) xa_resample(c, a[i], a[i], half);
      }
    }
  }
}

static void xa_clear(PsxCd *c) {
  memset(c->xa_hist, 0, sizeof(c->xa_hist));
  memset(c->xa_last, 0, sizeof(c->xa_last));
  c->xa_phase = c->xa_head = c->xa_count = 0;
}

void psx_cd_audio(Psx *p, int32_t *l, int32_t *r) {
  PsxCd *c = &p->cd;
  *l = *r = 0;
  if (!c->xa_count) return;
  int32_t a = c->xa_ring[c->xa_head][0], b = c->xa_ring[c->xa_head][1];
  c->xa_head = (c->xa_head + 1) % PSX_XA_RING;
  c->xa_count--;
  if (c->muted || c->adp_muted) return;
  *l = (a * c->vol_apply[0] + b * c->vol_apply[3]) >> 7;
  *r = (a * c->vol_apply[1] + b * c->vol_apply[2]) >> 7;
}

/* --- setores ----------------------------------------------------------------------- */

void psx_cd_sector_event(Psx *p) {
  PsxCd *c = &p->cd;
  uint8_t s[2352];
  if (!c->reading) return;
  c->seeking = false;
  psx_event_set(p, PSX_EV_CD_SECTOR, p->cycles + SECTOR_CYCLES / ((c->mode & MODE_SPEED) ? 2 : 1));
  if (!p->host.read_sector || !p->host.read_sector(p->host.user, c->cur, s)) {
    uint8_t e[2] = {(uint8_t)(stat(c) | 1), 0x10};
    c->reading = false;
    psx_event_clear(p, PSX_EV_CD_SECTOR);
    respond(p, 5, e, 2, NEXT_CYCLES);
    return;
  }
  c->last_read = c->cur++;
  memcpy(c->header, s + 12, 8);
  bool audio = s[15] == 2 && (s[18] & 0x44) == 0x44; /* som em tempo real */
  if (audio && (c->mode & MODE_XA)) {
    if (!(c->mode & MODE_FILTER) || (s[16] == c->filter_file && s[17] == c->filter_chan)) xa_sector(c, s);
    return;
  }
  if (audio && (c->mode & MODE_FILTER)) return;
  memcpy(c->incoming, s, sizeof(c->incoming));
  c->sector_ready = true;
  if (!(c->iflag & 7) && !c->queue_n) psx_cd_event(p);
}

bool psx_cd_loading(const Psx *p) { return p->cd.reading && !(p->cd.mode & (MODE_XA | MODE_FILTER)); }

static void start_read(Psx *p) {
  PsxCd *c = &p->cd;
  uint32_t period = SECTOR_CYCLES / ((c->mode & MODE_SPEED) ? 2 : 1), seek = 0;
  if (c->cur != c->loc) {
    uint32_t d = c->loc > c->cur ? c->loc - c->cur : c->cur - c->loc;
    /* De 1 ms (setor vizinho) a uns 200 ms (disco inteiro). */
    seek = PSX_CPU_HZ / 1000u + (d > 32 ? PSX_CPU_HZ / 50u + (uint32_t)((uint64_t)d * (PSX_CPU_HZ / 6u) / 330000u) : 0);
  }
  c->cur = c->loc;
  c->reading = true;
  c->seeking = false;
  c->motor = true;
  c->sector_ready = false;
  xa_clear(c);
  psx_event_set(p, PSX_EV_CD_SECTOR, p->cycles + ACK_CYCLES + seek + period);
}
static void stop_read(Psx *p) {
  PsxCd *c = &p->cd;
  c->reading = false;
  c->sector_ready = false;
  psx_event_clear(p, PSX_EV_CD_SECTOR);
}

/* --- comandos ------------------------------------------------------------------------ */

static void command(Psx *p, uint8_t cmd) {
  PsxCd *c = &p->cd;
  uint8_t a[16], n = c->param_n, r[8];
  memcpy(a, c->params, sizeof(a));
  c->param_n = 0;
  if (p->host.log_cd) psx_log(p, "cd: comando %02X (%d) %02X %02X %02X", cmd, n, a[0], a[1], a[2]);
  switch (cmd) {
    case 0x01: respond_stat(p, 3, ACK_CYCLES); break;
    case 0x02: { /* Setloc */
      uint32_t lba = (unbcd(a[0]) * 60 + unbcd(a[1])) * 75 + unbcd(a[2]);
      c->loc = lba >= 150 ? lba - 150 : 0;
      respond_stat(p, 3, ACK_CYCLES);
      break;
    }
    case 0x03: /* Play (faixa de áudio): o disco dos jogos do hub só tem dados */
      respond_stat(p, 3, ACK_CYCLES);
      break;
    case 0x06: case 0x1B: /* ReadN, ReadS */
      start_read(p);
      respond_stat(p, 3, ACK_CYCLES);
      break;
    case 0x07: /* MotorOn */
      c->motor = true;
      respond_stat(p, 3, ACK_CYCLES);
      respond_stat(p, 2, ACK_CYCLES);
      break;
    case 0x08: /* Stop */
      respond_stat(p, 3, ACK_CYCLES);
      stop_read(p);
      c->motor = false;
      respond_stat(p, 2, PSX_CPU_HZ / 60u);
      break;
    case 0x09: { /* Pause: a segunda resposta demora mais com o leitor andando */
      bool was = c->reading;
      respond_stat(p, 3, ACK_CYCLES);
      stop_read(p);
      respond_stat(p, 2, was ? ((c->mode & MODE_SPEED) ? 1097107u : 2168860u) : 7000u);
      break;
    }
    case 0x0A: /* Init */
      stop_read(p);
      c->mode = 0x20;
      c->motor = true;
      c->muted = false;
      respond_stat(p, 3, ACK_CYCLES);
      respond_stat(p, 2, PSX_CPU_HZ / 30u);
      break;
    case 0x0B:
      c->muted = true;
      respond_stat(p, 3, ACK_CYCLES);
      break;
    case 0x0C:
      c->muted = false;
      respond_stat(p, 3, ACK_CYCLES);
      break;
    case 0x0D:
      c->filter_file = a[0];
      c->filter_chan = a[1];
      respond_stat(p, 3, ACK_CYCLES);
      break;
    case 0x0E:
      c->mode = a[0];
      respond_stat(p, 3, ACK_CYCLES);
      break;
    case 0x0F:
      r[0] = stat(c);
      r[1] = c->mode;
      r[2] = 0;
      r[3] = c->filter_file;
      r[4] = c->filter_chan;
      respond(p, 3, r, 5, ACK_CYCLES);
      break;
    case 0x10: respond(p, 3, c->header, 8, ACK_CYCLES); break; /* GetlocL */
    case 0x11: { /* GetlocP: faixa 1, índice 1, tempo na faixa e no disco */
      uint32_t t = c->last_read, d = t + 150;
      r[0] = r[1] = 1;
      r[2] = bcd(t / 4500);
      r[3] = bcd(t / 75 % 60);
      r[4] = bcd(t % 75);
      r[5] = bcd(d / 4500);
      r[6] = bcd(d / 75 % 60);
      r[7] = bcd(d % 75);
      respond(p, 3, r, 8, ACK_CYCLES);
      break;
    }
    case 0x13:
      r[0] = stat(c);
      r[1] = r[2] = 1;
      respond(p, 3, r, 3, ACK_CYCLES);
      break;
    case 0x14: { /* GetTD: começo da faixa 1, ou o fim do disco */
      uint32_t t = unbcd(a[0]) ? 150 : p->host.sectors + 150;
      r[0] = stat(c);
      r[1] = bcd(t / 4500);
      r[2] = bcd(t / 75 % 60);
      respond(p, 3, r, 3, ACK_CYCLES);
      break;
    }
    case 0x15: case 0x16: /* SeekL, SeekP */
      stop_read(p);
      c->cur = c->last_read = c->loc;
      r[0] = (uint8_t)(stat(c) | 0x40);
      respond(p, 3, r, 1, ACK_CYCLES);
      respond_stat(p, 2, PSX_CPU_HZ / 50u);
      break;
    case 0x19: /* Test: versão do controlador */
      if (a[0] == 0x20) {
        static const uint8_t version[4] = {0x94, 0x09, 0x19, 0xC0};
        respond(p, 3, version, 4, ACK_CYCLES);
      } else {
        respond_stat(p, 3, ACK_CYCLES);
      }
      break;
    case 0x1A: { /* GetID */
      static const uint8_t id[8] = {0x02, 0x00, 0x20, 0x00, 'S', 'C', 'E', 'A'};
      respond_stat(p, 3, ACK_CYCLES);
      respond(p, 2, id, 8, 18944u);
      break;
    }
    case 0x1E: /* ReadTOC */
      respond_stat(p, 3, ACK_CYCLES);
      respond_stat(p, 2, PSX_CPU_HZ / 2u);
      break;
    default:
      psx_log(p, "cd: comando desconhecido %02X", cmd);
      r[0] = (uint8_t)(stat(c) | 1);
      r[1] = 0x40;
      respond(p, 5, r, 2, ACK_CYCLES);
      break;
  }
}

/* --- registradores ---------------------------------------------------------------------- */

uint32_t psx_cd_read(Psx *p, uint32_t reg) {
  PsxCd *c = &p->cd;
  switch (reg) {
    case 0: {
      uint32_t s = c->index;
      if (c->param_n == 0) s |= 0x08;
      if (c->param_n < 16) s |= 0x10;
      if (c->resp_pos < c->resp_n) s |= 0x20;
      if (c->fifo_pos < c->fifo_len) s |= 0x40;
      if (c->queue_n && c->queue[0].irq == 3) s |= 0x80; /* comando em andamento */
      return s;
    }
    case 1: {
      if (c->resp_pos >= c->resp_n) return 0;
      return c->resp[c->resp_pos++];
    }
    case 2: return c->fifo_pos < c->fifo_len ? c->fifo[c->fifo_pos++] : 0;
    default: return (c->index & 1) ? (c->iflag | 0xE0u) : (c->ie | 0xE0u);
  }
}

uint32_t psx_cd_dma_word(Psx *p) {
  PsxCd *c = &p->cd;
  uint32_t v = 0;
  for (int i = 0; i < 4; i++)
    if (c->fifo_pos < c->fifo_len) v |= (uint32_t)c->fifo[c->fifo_pos++] << (8 * i);
  return v;
}

void psx_cd_write(Psx *p, uint32_t reg, uint32_t v) {
  PsxCd *c = &p->cd;
  uint8_t b = (uint8_t)v;
  if (reg == 0) {
    c->index = b & 3;
    return;
  }
  switch (c->index * 4 + reg) {
    case 0 * 4 + 1: command(p, b); break;
    case 0 * 4 + 2:
      if (c->param_n < 16) c->params[c->param_n++] = b;
      break;
    case 0 * 4 + 3: /* pedido de dados */
      if (b & 0x80) {
        if (!c->bfrd) {
          bool raw = c->mode & MODE_RAW;
          c->fifo_len = raw ? 2340 : 2048;
          c->fifo_pos = 0;
          memcpy(c->fifo, c->sector + (raw ? 12 : 24), c->fifo_len);
        }
        c->bfrd = true;
      } else {
        c->bfrd = false;
        c->fifo_pos = c->fifo_len = 0;
      }
      break;
    case 1 * 4 + 2: c->ie = b & 0x1F; break;
    case 1 * 4 + 3:
      c->iflag &= (uint8_t)~(b & 0x1F);
      if (b & 0x40) c->param_n = 0;
      if (!(c->iflag & 7)) {
        c->resp_n = c->resp_pos = 0;
        if (c->queue_n) schedule(p, c->queue[0].irq == 3 ? NEXT_CYCLES : c->queue[0].delay);
        else if (c->sector_ready) schedule(p, NEXT_CYCLES);
      }
      break;
    case 2 * 4 + 2: c->vol_next[0] = b; break;
    case 2 * 4 + 3: c->vol_next[1] = b; break;
    case 3 * 4 + 1: c->vol_next[2] = b; break;
    case 3 * 4 + 2: c->vol_next[3] = b; break;
    case 3 * 4 + 3:
      c->adp_muted = b & 1;
      if (b & 0x20) memcpy(c->vol_apply, c->vol_next, sizeof(c->vol_apply));
      break;
    default: break;
  }
}

void psx_cd_reset(Psx *p) {
  PsxCd *c = &p->cd;
  memset(c, 0, sizeof(*c));
  c->motor = true;
  c->ie = 0x1F; /* a BIOS deixa todas ligadas */
  c->mode = 0x20;
  c->vol_apply[0] = c->vol_apply[2] = 0x80;
  c->vol_next[0] = c->vol_next[2] = 0x80;
}

/*
 * Registradores dos aparelhos (1F801000 a 1F802FFF), temporizadores e DMA.
 */
#include "psx.h"
#include "psx_scene.h"

/* --- temporizadores --------------------------------------------------------- */

/* Quantas linhas o vídeo já desenhou até o ciclo t. */
static uint64_t lines_at(const Psx *p, uint64_t t) {
  uint64_t base = p->frame * PSX_LINES;
  if (t < p->frame_start) return base;
  return base + (t - p->frame_start) * PSX_LINES / PSX_FRAME_CYCLES;
}
/* Primeiro ciclo em que lines_at chega a n. */
static uint64_t line_start(const Psx *p, uint64_t n) {
  uint64_t base = p->frame * PSX_LINES;
  if (n <= base) return p->frame_start;
  return p->frame_start + ((n - base) * PSX_FRAME_CYCLES + PSX_LINES - 1) / PSX_LINES;
}
static uint32_t dot_div(const Psx *p) {
  static const uint8_t div[4] = {10, 8, 5, 4};
  return (p->gpu.disp_mode & 0x40) ? 7 : div[p->gpu.disp_mode & 3];
}

enum { CLOCK_CPU, CLOCK_CPU8, CLOCK_DOT, CLOCK_LINE };
static int timer_clock(const Psx *p, int n) {
  uint32_t src = (p->timer[n].mode >> 8) & 3;
  if (n == 0) return (src & 1) ? CLOCK_DOT : CLOCK_CPU;
  if (n == 1) return (src & 1) ? CLOCK_LINE : CLOCK_CPU;
  return (src & 2) ? CLOCK_CPU8 : CLOCK_CPU;
}
static bool timer_stopped(const Psx *p, int n) {
  uint32_t m = p->timer[n].mode;
  return n == 2 && (m & 1) && (((m >> 1) & 3) == 0 || ((m >> 1) & 3) == 3);
}
static uint64_t timer_ticks(const Psx *p, int n) {
  const PsxTimer *t = &p->timer[n];
  if (timer_stopped(p, n)) return 0;
  uint64_t dt = p->cycles - t->start;
  switch (timer_clock(p, n)) {
    case CLOCK_CPU8: return dt / 8;
    case CLOCK_DOT: return dt * 11 / (7u * dot_div(p));
    case CLOCK_LINE: return lines_at(p, p->cycles) - lines_at(p, t->start);
    default: return dt;
  }
}
static uint32_t timer_period(const PsxTimer *t) {
  return (t->mode & 8) && t->target ? t->target + 1 : 0x10000u;
}
static uint32_t timer_value(const Psx *p, int n) {
  const PsxTimer *t = &p->timer[n];
  uint64_t v = t->base + timer_ticks(p, n);
  /* Contador acima do alvo: ainda vai até FFFF antes de voltar. */
  if (t->base >= timer_period(t)) return v < 0x10000u ? (uint32_t)v : (uint32_t)((v - 0x10000u) % timer_period(t));
  return (uint32_t)(v % timer_period(t));
}
static uint64_t timer_when(const Psx *p, int n, uint64_t ticks) {
  const PsxTimer *t = &p->timer[n];
  switch (timer_clock(p, n)) {
    case CLOCK_CPU8: return t->start + ticks * 8;
    case CLOCK_DOT: return t->start + (ticks * 7u * dot_div(p) + 10) / 11;
    case CLOCK_LINE: return line_start(p, lines_at(p, t->start) + ticks);
    default: return t->start + ticks;
  }
}
static void timer_rebase(Psx *p, int n) {
  uint32_t v = timer_value(p, n);
  p->timer[n].base = v;
  p->timer[n].start = p->cycles;
}
/* Conta a partir de agora e agenda a próxima chegada ao alvo ou ao fim. */
static void timer_schedule(Psx *p, int n) {
  PsxTimer *t = &p->timer[n];
  PsxEventId ev = (PsxEventId)(PSX_EV_TMR0 + n);
  if (!(t->mode & 0x30) || timer_stopped(p, n)) {
    psx_event_clear(p, ev);
    return;
  }
  uint64_t best = UINT64_MAX;
  if (t->mode & 0x10) {
    uint32_t d = t->target > t->base ? t->target - t->base : t->target + timer_period(t) - t->base % timer_period(t);
    if (d == 0) d = timer_period(t);
    best = d;
  }
  if ((t->mode & 0x20) && !((t->mode & 8) && t->target < 0xFFFF)) {
    uint32_t d = 0xFFFFu > t->base ? 0xFFFFu - t->base : 0x10000u;
    if (d < best) best = d;
  }
  if (best == UINT64_MAX) psx_event_clear(p, ev);
  else psx_event_set(p, ev, timer_when(p, n, best));
}
void psx_timer_event(Psx *p, int n) {
  PsxTimer *t = &p->timer[n];
  timer_rebase(p, n);
  t->mode &= ~0x400u;
  if (t->mode & 0x10) t->mode |= 0x800u;
  else t->mode |= 0x1000u;
  psx_irq_raise(p, PSX_IRQ_TMR0 << n);
  if (t->mode & 0x40) timer_schedule(p, n);
  else psx_event_clear(p, (PsxEventId)(PSX_EV_TMR0 + n));
}
static uint32_t timer_read(Psx *p, uint32_t off) {
  int n = (int)(off >> 4) & 3;
  if (n > 2) return 0;
  PsxTimer *t = &p->timer[n];
  switch (off & 12) {
    case 0: return timer_value(p, n);
    case 4: {
      uint32_t m = t->mode;
      uint64_t v = t->base + timer_ticks(p, n);
      if (t->target && v >= t->target) m |= 0x800u;
      if (v >= 0xFFFF && timer_period(t) == 0x10000u) m |= 0x1000u;
      t->mode = (t->mode & ~0x1800u) | 0x400u;
      return m;
    }
    case 8: return t->target;
    default: return 0;
  }
}
static void timer_write(Psx *p, uint32_t off, uint32_t v) {
  int n = (int)(off >> 4) & 3;
  if (n > 2) return;
  PsxTimer *t = &p->timer[n];
  switch (off & 12) {
    case 0:
      t->base = v & 0xFFFFu;
      t->start = p->cycles;
      break;
    case 4:
      t->mode = (v & 0x3FFu) | 0x400u;
      t->base = 0;
      t->start = p->cycles;
      break;
    case 8:
      timer_rebase(p, n);
      t->target = v & 0xFFFFu;
      break;
    default: return;
  }
  timer_schedule(p, n);
}
void psx_timers_reset(Psx *p) {
  memset(p->timer, 0, sizeof(p->timer));
  for (int n = 0; n < 3; n++) p->timer[n].mode = 0x400u;
}

/* --- DMA -------------------------------------------------------------------- */

static void dicr_update(Psx *p) {
  bool old = p->dicr >> 31;
  bool now = (p->dicr & 0x8000u) || ((p->dicr & 0x800000u) && ((p->dicr >> 24) & (p->dicr >> 16) & 0x7Fu));
  p->dicr = (p->dicr & 0x7FFFFFFFu) | (now ? 0x80000000u : 0);
  if (now && !old) psx_irq_raise(p, PSX_IRQ_DMA);
}

static uint32_t ram32(const Psx *p, uint32_t a) {
  uint32_t v;
  memcpy(&v, p->ram + (a & 0x1FFFFCu), 4);
  return v;
}
static void ram32_set(Psx *p, uint32_t a, uint32_t v) { memcpy(p->ram + (a & 0x1FFFFCu), &v, 4); }

static uint32_t dma_words(const PsxDmaChannel *d) {
  uint32_t n = d->bcr & 0xFFFFu, blocks = d->bcr >> 16;
  if (!n) n = 0x10000u;
  if (((d->chcr >> 9) & 3) == 1) return n * (blocks ? blocks : 0x10000u);
  return n;
}

static void dma_run(Psx *p, int ch) {
  PsxDmaChannel *d = &p->dma[ch];
  uint32_t a = d->madr & 0x1FFFFCu, words = dma_words(d), mode = (d->chcr >> 9) & 3;
  uint32_t step = (d->chcr & 2) ? (uint32_t)-4 : 4u;
  uint64_t cost = words;
  switch (ch) {
    case 0:
      for (uint32_t i = 0; i < words; i++, a += step) psx_mdec_dma_in(p, ram32(p, a));
      break;
    case 1:
      for (uint32_t i = 0; i < words; i++, a += step) {
        uint32_t v;
        if (!psx_mdec_dma_out(p, &v)) { /* sem dados: continua ligado e o canal 0 o acorda */
          uint32_t n = d->bcr & 0xFFFFu, left = words - i;
          d->madr = a;
          d->bcr = mode == 1 && n ? ((left + n - 1) / n) << 16 | n : left & 0xFFFFu;
          return;
        }
        ram32_set(p, a, v);
      }
      cost = words * 4;
      break;
    case 2:
      if (mode == 2) {
        /* Uma lista que passa duas vezes pelo mesmo lugar não acaba: mais
         * palavras do que há na RAM é sinal disso. */
        for (cost = 0; cost <= PSX_RAM_SIZE / 4;) {
          uint32_t head = ram32(p, a), n = head >> 24;
          if (p->host.scene) psx_scene_node(p, a);
          for (uint32_t i = 1; i <= n; i++) psx_gpu_gp0(p, ram32(p, a + i * 4));
          cost += n + 1;
          if (head & 0x800000u) break;
          a = head & 0x1FFFFCu;
        }
        if (p->host.scene) psx_scene_node(p, 0);
        d->madr = 0xFFFFFFu;
      } else if (d->chcr & 1) {
        for (uint32_t i = 0; i < words; i++, a += step) psx_gpu_gp0(p, ram32(p, a));
      } else {
        for (uint32_t i = 0; i < words; i++, a += step) ram32_set(p, a, psx_gpu_read(p));
      }
      break;
    case 3:
      for (uint32_t i = 0; i < words; i++, a += step) ram32_set(p, a, psx_cd_dma_word(p));
      if (p->host.code_changed && words) p->host.code_changed(p, step == 4 ? a - words * 4 : a + 4, words * 4);
      cost = words * 24;
      break;
    case 4: {
      uint32_t buf[256];
      bool to_spu = d->chcr & 1;
      for (uint32_t done = 0; done < words;) {
        uint32_t n = words - done > 256 ? 256 : words - done;
        if (to_spu)
          for (uint32_t i = 0; i < n; i++) buf[i] = ram32(p, a + i * step);
        psx_spu_dma(p, buf, n, to_spu);
        if (!to_spu)
          for (uint32_t i = 0; i < n; i++) ram32_set(p, a + i * step, buf[i]);
        a += n * step;
        done += n;
      }
      cost = words * 4;
      break;
    }
    case 6: /* lista vazia, de trás para a frente */
      for (uint32_t i = 0; i < words; i++, a -= 4) ram32_set(p, a, i + 1 == words ? 0xFFFFFFu : (a - 4) & 0x1FFFFFu);
      break;
    default: break;
  }
  if (mode == 1) {
    d->madr = a & 0xFFFFFFu;
    d->bcr &= 0xFFFFu;
  }
  d->chcr &= ~0x10000000u;
  psx_event_set(p, (PsxEventId)(PSX_EV_DMA0 + ch), p->cycles + cost + 16);
}

static bool dma_enabled(const Psx *p, int ch) { return (p->dpcr >> (ch * 4 + 3)) & 1; }

static void dma_start(Psx *p, int ch) {
  PsxDmaChannel *d = &p->dma[ch];
  if (!(d->chcr & 0x1000000u) || !dma_enabled(p, ch)) return;
  if (((d->chcr >> 9) & 3) == 0 && !(d->chcr & 0x10000000u) && ch != 4) return; /* espera o gatilho; o SPU pede sozinho */
  if (p->ev_time[PSX_EV_DMA0 + ch] != UINT64_MAX) return;            /* já terminando */
  dma_run(p, ch);
}

void psx_dma_done(Psx *p, int ch) {
  p->dma[ch].chcr &= ~0x11000000u;
  if ((p->dicr >> (16 + ch)) & 1) {
    p->dicr |= 1u << (24 + ch);
    dicr_update(p);
  }
  if (ch == 0) dma_start(p, 1);
}

static uint32_t dma_read(Psx *p, uint32_t off) {
  uint32_t ch = off >> 4;
  if (off == 0x70) return p->dpcr;
  if (off == 0x74) return p->dicr;
  if (ch > 6) return 0;
  switch (off & 12) {
    case 0: return p->dma[ch].madr;
    case 4: return p->dma[ch].bcr;
    case 8: return p->dma[ch].chcr;
    default: return 0;
  }
}
static void dma_write(Psx *p, uint32_t off, uint32_t v) {
  uint32_t ch = off >> 4;
  if (off == 0x70) {
    p->dpcr = v;
    for (int i = 0; i < 7; i++) dma_start(p, i);
    return;
  }
  if (off == 0x74) {
    p->dicr = (p->dicr & 0xFF000000u & ~(v & 0x7F000000u)) | (v & 0x00FF803Fu);
    dicr_update(p);
    return;
  }
  if (ch > 6) return;
  switch (off & 12) {
    case 0: p->dma[ch].madr = v & 0xFFFFFFu; break;
    case 4: p->dma[ch].bcr = v; break;
    case 8:
      /* Outro pedido antes de o anterior acabar de contar o tempo: os dados
       * daquele já foram, então ele termina aqui e o novo não se perde. */
      if ((v & 0x1000000u) && p->ev_time[PSX_EV_DMA0 + ch] != UINT64_MAX) {
        psx_event_clear(p, (PsxEventId)(PSX_EV_DMA0 + ch));
        psx_dma_done(p, (int)ch);
      }
      p->dma[ch].chcr = ch == 6 ? (v & 0x51000000u) | 2u : v & 0x71770703u;
      if (!(v & 0x1000000u)) psx_event_clear(p, (PsxEventId)(PSX_EV_DMA0 + ch));
      dma_start(p, (int)ch);
      break;
    default: break;
  }
}

/* --- leitura e escrita -------------------------------------------------------- */

/* Registradores de 32 bits lidos em pedaços. */
static uint32_t part(uint32_t v, uint32_t addr) { return v >> ((addr & 3) * 8); }

uint32_t psx_io_read(Psx *p, uint32_t addr, int size) {
  uint32_t a = addr & 0x1FFFFFFFu, w = a & ~3u;
  if (a >= 0x1F801C00u && a < 0x1F801E80u) {
    uint32_t reg = (a - 0x1F801C00u) >> 1;
    uint32_t v = psx_spu_read(p, reg);
    if (size == 4) return v | (psx_spu_read(p, reg + 1) << 16);
    return size == 1 ? v >> ((a & 1) * 8) : v;
  }
  if (a >= 0x1F801800u && a < 0x1F801804u) {
    uint32_t v = psx_cd_read(p, a & 3);
    for (int i = 1; i < size; i++) v |= psx_cd_read(p, (a & 3) == 2 ? 2 : (a + (uint32_t)i) & 3) << (8 * i);
    return v;
  }
  if (w == 0x1F801070u) return part(p->istat, a);
  if (w == 0x1F801074u) return part(p->imask, a);
  if (a >= 0x1F801080u && a < 0x1F801100u) return part(dma_read(p, w - 0x1F801080u), a);
  if (a >= 0x1F801100u && a < 0x1F801130u) return part(timer_read(p, w - 0x1F801100u), a);
  if (w == 0x1F801810u) return psx_gpu_read(p);
  if (w == 0x1F801814u) return psx_gpu_stat(p);
  if (w == 0x1F801820u || w == 0x1F801824u) return psx_mdec_read(p, (w >> 2) & 1);
  if (a >= 0x1F801040u && a < 0x1F801050u) {
    uint32_t v = psx_sio_read(p, a & 15);
    return size == 4 && (a & 15) == 8 ? v | psx_sio_read(p, 10) << 16 : v;
  }
  if (a >= 0x1F801050u && a < 0x1F801060u) return a == 0x1F801054u ? 5u : part(p->sio[(w >> 2) & 7], a);
  if (a >= 0x1F801000u && a < 0x1F801024u) return part(p->memctl[(w >> 2) & 15], a);
  if (w == 0x1F801060u) return p->ram_size;
  if (addr == 0xFFFE0130u) return p->cache_ctl;
  if (a >= 0x1F000000u && a < 0x1F800000u) return 0xFFFFFFFFu; /* expansão: nada ligado */
  if (a >= 0x1F802000u && a < 0x1F803000u) return 0;
  psx_log(p, "leitura de %d bytes em %08X (pc %08X)", size, addr, p->pc);
  return 0;
}

void psx_io_write(Psx *p, uint32_t addr, uint32_t v, int size) {
  uint32_t a = addr & 0x1FFFFFFFu, w = a & ~3u, sh = (a & 3) * 8;
  if (a >= 0x1F801C00u && a < 0x1F801E80u) {
    uint32_t reg = (a - 0x1F801C00u) >> 1;
    if (size == 1 && (a & 1)) return;
    psx_spu_write(p, reg, v & 0xFFFFu);
    if (size == 4) psx_spu_write(p, reg + 1, v >> 16);
    return;
  }
  if (a >= 0x1F801800u && a < 0x1F801804u) {
    psx_cd_write(p, a & 3, v & 0xFFu);
    return;
  }
  if (w == 0x1F801070u) {
    p->istat &= size == 4 ? v : (v << sh) | ~((size == 2 ? 0xFFFFu : 0xFFu) << sh);
    return;
  }
  if (w == 0x1F801074u) {
    p->imask = (v << sh) & 0x7FFu;
    p->next_event = 0;
    return;
  }
  if (a >= 0x1F801080u && a < 0x1F801100u) {
    if (size != 4) { /* escrita em pedaço: junta com o valor atual */
      uint32_t mask = (size == 2 ? 0xFFFFu : 0xFFu) << sh;
      uint32_t old = dma_read(p, w - 0x1F801080u);
      if (w == 0x1F8010F4u) old &= 0x00FFFFFFu; /* os bits de aviso são apagados com 1 */
      v = (old & ~mask) | ((v << sh) & mask);
    }
    dma_write(p, w - 0x1F801080u, v);
    return;
  }
  if (a >= 0x1F801100u && a < 0x1F801130u) {
    timer_write(p, w - 0x1F801100u, v & 0xFFFFu);
    return;
  }
  if (w == 0x1F801810u) {
    psx_gpu_gp0(p, v);
    return;
  }
  if (w == 0x1F801814u) {
    psx_gpu_gp1(p, v);
    return;
  }
  if (w == 0x1F801820u || w == 0x1F801824u) {
    psx_mdec_write(p, (w >> 2) & 1, v);
    return;
  }
  if (a >= 0x1F801040u && a < 0x1F801050u) {
    psx_sio_write(p, a & 15, v);
    if (size == 4 && ((a & 15) == 8 || (a & 15) == 12)) psx_sio_write(p, (a & 15) + 2, v >> 16);
    return;
  }
  if (a >= 0x1F801050u && a < 0x1F801060u) {
    p->sio[(w >> 2) & 7] = v;
    return;
  }
  if (a >= 0x1F801000u && a < 0x1F801024u) {
    p->memctl[(w >> 2) & 15] = v;
    return;
  }
  if (w == 0x1F801060u) {
    p->ram_size = v;
    return;
  }
  if (addr == 0xFFFE0130u) {
    p->cache_ctl = v;
    return;
  }
  if (a >= 0x1F802000u && a < 0x1F803000u) return;
  psx_log(p, "escrita de %d bytes em %08X = %08X (pc %08X)", size, addr, v, p->pc);
}

/* O console: relógio dos aparelhos, quadro, disco (ISO 9660) e partida. */
#include "psx.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

void psx_log(Psx *p, const char *fmt, ...) {
  char text[512];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(text, sizeof(text), fmt, ap);
  va_end(ap);
  fprintf(stderr, "psx[%llu]: %s\n", (unsigned long long)p->frame, text);
}

/* --- eventos ----------------------------------------------------------------- */

static void recompute(Psx *p) {
  uint64_t best = UINT64_MAX;
  for (int i = 0; i < PSX_EV_COUNT; i++)
    if (p->ev_time[i] < best) best = p->ev_time[i];
  p->next_event = best;
}
void psx_event_set(Psx *p, PsxEventId ev, uint64_t when) {
  p->ev_time[ev] = when;
  if (when < p->next_event) p->next_event = when;
}
void psx_event_clear(Psx *p, PsxEventId ev) { p->ev_time[ev] = UINT64_MAX; }

void psx_irq_raise(Psx *p, uint32_t bits) {
  p->istat |= bits;
  p->next_event = 0;
}

static void vblank(Psx *p) {
  p->frame_start += PSX_FRAME_CYCLES;
  p->frame++;
  p->gpu.field ^= 1;
  psx_event_set(p, PSX_EV_VBLANK, p->frame_start + PSX_FRAME_CYCLES);
  psx_irq_raise(p, PSX_IRQ_VBLANK);
  p->host.frame_done = true;
}

void psx_poll(Psx *p) {
  for (;;) {
    int due = -1;
    uint64_t best = UINT64_MAX;
    for (int i = 0; i < PSX_EV_COUNT; i++)
      if (p->ev_time[i] <= p->cycles && p->ev_time[i] < best) {
        best = p->ev_time[i];
        due = i;
      }
    if (due < 0) break;
    p->ev_time[due] = UINT64_MAX;
    switch (due) {
      case PSX_EV_VBLANK: vblank(p); break;
      case PSX_EV_TMR0: case PSX_EV_TMR1: case PSX_EV_TMR2: psx_timer_event(p, due - PSX_EV_TMR0); break;
      case PSX_EV_CD: psx_cd_event(p); break;
      case PSX_EV_CD_SECTOR: psx_cd_sector_event(p); break;
      case PSX_EV_SPU: psx_spu_sync(p); break;
      case PSX_EV_CARD: psx_bios_card_event(p); break;
      case PSX_EV_SIO: psx_sio_event(p); break;
      default: psx_dma_done(p, due - PSX_EV_DMA0); break;
    }
  }
  recompute(p);
  /* Com o kernel tratando uma interrupção, a próxima espera a volta. */
  if ((p->istat & p->imask) && (p->sr & 0x401u) == 0x401u && !p->k.in_exception) psx_bios_interrupt(p);
}

void psx_step(Psx *p) {
  if (p->cycles >= p->next_event) {
    psx_poll(p);
    return;
  }
  uint32_t f = p->pc & 0x1FFFFFFFu;
  if (f < 0x10000u) {
    psx_bios_exec(p);
    return;
  }
  if (p->host.native && f < PSX_RAM_SIZE) {
    PsxBlockFn fn = p->host.native[f >> 2];
    if (fn) {
      p->host.native_blocks++;
      fn(p);
      return;
    }
  }
  psx_interp_block(p);
}

void psx_begin_frame(Psx *p) {
  p->host.frame_done = false;
  p->host.audio_frames = 0;
}

void psx_run_frame(Psx *p) {
  psx_begin_frame(p);
  while (!p->host.frame_done) psx_step(p);
  psx_spu_sync(p);
}

/* --- partida ------------------------------------------------------------------ */

void psx_reset(Psx *p) {
  memset(p, 0, PSX_SAVE_BYTES); /* os cartões ficam */
  for (int i = 0; i < PSX_EV_COUNT; i++) p->ev_time[i] = UINT64_MAX;
  p->dpcr = 0x07654321u;
  p->ram_size = 0xB88u;
  psx_timers_reset(p);
  psx_gpu_reset(p);
  psx_spu_reset(p);
  psx_cd_reset(p);
  psx_mdec_reset(p);
  psx_sio_reset(p);
  psx_bios_reset(p);
  psx_event_set(p, PSX_EV_VBLANK, PSX_FRAME_CYCLES);
  recompute(p);
}

/* A versão 2 não tinha a porta dos controles: um evento e uma struct a menos.
 * Ela acabava no fim do kernel, e sio0 começa no múltiplo de 8 seguinte. */
bool psx_state_import(Psx *p, uint32_t version, const uint8_t *data, size_t size) {
  if (version == PSX_STATE_VERSION) {
    if (size != PSX_SAVE_BYTES) return false;
    memcpy(p, data, size);
    return true;
  }
  const size_t head = offsetof(Psx, ev_time) + PSX_EV_SIO * sizeof(uint64_t);
  const size_t rest = offsetof(Psx, frame_start), tail = offsetof(Psx, sio0) - rest;
  if (version != 2 || size > head + tail || head + tail - size >= 8) return false;
  memcpy(p, data, head);
  p->ev_time[PSX_EV_SIO] = UINT64_MAX;
  memcpy((uint8_t *)p + rest, data + head, size - head);
  psx_sio_reset(p);
  return true;
}

bool psx_load_exe(Psx *p, const uint8_t *exe, size_t size) {
  uint32_t h[16];
  if (size < 0x800 || memcmp(exe, "PS-X EXE", 8) != 0) return false;
  memcpy(h, exe, sizeof(h));
  uint32_t dst = h[6] & 0x1FFFFFFFu, n = h[7];
  if (n > size - 0x800) n = (uint32_t)(size - 0x800);
  if (dst + n > PSX_RAM_SIZE) return false;
  memcpy(p->ram + dst, exe + 0x800, n);
  if (h[11] && (h[10] & 0x1FFFFFFFu) + h[11] <= PSX_RAM_SIZE) memset(p->ram + (h[10] & 0x1FFFFFFFu), 0, h[11]);
  p->pc = h[4];
  p->r[28] = h[5];
  p->r[29] = p->r[30] = h[12] ? h[12] + h[13] : 0x801FFF00u;
  p->r[31] = 0;
  return true;
}

/* --- disco ---------------------------------------------------------------------- */

static bool disc_user(Psx *p, uint32_t lba, uint8_t *out) {
  uint8_t raw[2352];
  if (!p->host.read_sector || !p->host.read_sector(p->host.user, lba, raw)) return false;
  memcpy(out, raw + 24, 2048);
  return true;
}
static uint32_t le32(const uint8_t *b) {
  return b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
}
static char upper(char c) { return c >= 'a' && c <= 'z' ? (char)(c - 32) : c; }

static bool name_matches(const uint8_t *rec, const char *want, size_t n) {
  size_t len = rec[32];
  const char *name = (const char *)rec + 33;
  size_t have = 0;
  while (have < len && name[have] != ';') have++;
  if (have != n) return false;
  for (size_t i = 0; i < n; i++)
    if (upper(name[i]) != upper(want[i])) return false;
  return true;
}

uint32_t psx_disc_file(Psx *p, const char *path, uint32_t *lba, uint8_t *out, uint32_t max) {
  uint8_t s[2048];
  if (!disc_user(p, 16, s) || memcmp(s + 1, "CD001", 5) != 0) return 0;
  uint32_t dir = le32(s + 158), size = le32(s + 166);
  while (*path == '\\' || *path == '/') path++;
  while (*path) {
    size_t n = 0, skip;
    while (path[n] && path[n] != '\\' && path[n] != '/' && path[n] != ';') n++;
    skip = n;
    while (path[skip] && path[skip] != '\\' && path[skip] != '/') skip++;
    bool found = false;
    for (uint32_t done = 0; done < size && !found; done += 2048) {
      if (!disc_user(p, dir + done / 2048, s)) return 0;
      for (uint32_t o = 0; o < 2048 && s[o]; o += s[o])
        if (name_matches(s + o, path, n)) {
          dir = le32(s + o + 2);
          size = le32(s + o + 10);
          found = true;
          break;
        }
    }
    if (!found) return 0;
    path += skip;
    while (*path == '\\' || *path == '/') path++;
  }
  if (lba) *lba = dir;
  if (out) {
    uint32_t n = size < max ? size : max;
    for (uint32_t done = 0; done < n; done += 2048) {
      if (!disc_user(p, dir + done / 2048, s)) return 0;
      memcpy(out + done, s, n - done < 2048 ? n - done : 2048);
    }
  }
  return size;
}

bool psx_boot_disc(Psx *p, char *exe_name, size_t n) {
  char cnf[1024], name[64] = "PSX.EXE";
  uint32_t len = psx_disc_file(p, "SYSTEM.CNF", NULL, (uint8_t *)cnf, sizeof(cnf) - 1);
  uint32_t stack = 0x801FFF00u;
  if (len) {
    cnf[len < sizeof(cnf) ? len : sizeof(cnf) - 1] = 0;
    const char *b = strstr(cnf, "BOOT");
    if (b && (b = strchr(b, ':')) != NULL) {
      size_t i = 0;
      b++;
      while (*b == '\\' || *b == '/') b++;
      while (b[i] && b[i] != ';' && b[i] != '\r' && b[i] != '\n' && b[i] != ' ' && i < sizeof(name) - 1) {
        name[i] = b[i];
        i++;
      }
      name[i] = 0;
    }
    if ((b = strstr(cnf, "STACK")) != NULL && (b = strchr(b, '=')) != NULL) stack = (uint32_t)strtoul(b + 1, NULL, 16);
  }
  uint32_t size = psx_disc_file(p, name, NULL, NULL, 0);
  if (!size || size > PSX_RAM_SIZE) return false;
  uint8_t *exe = (uint8_t *)malloc(size);
  if (!exe) return false;
  bool ok = psx_disc_file(p, name, NULL, exe, size) == size && psx_load_exe(p, exe, size);
  if (ok && !le32(exe + 0x30)) p->r[29] = p->r[30] = stack;
  free(exe);
  if (exe_name) snprintf(exe_name, n, "%s", name);
  return ok;
}

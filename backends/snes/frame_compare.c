/* Comparador por quadro: ver frame_compare.h. */
#include "frame_compare.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <snesrecomp/bus.h>

/* LakeSnes (vem com o snesrecomp). */
#include "cpu.h"
#include "ppu.h"
#include "snes.h"

extern Snes *snesrecomp_get_snes(void);
extern bool (*g_cpuRecompHook)(Cpu *);

#define WRAM_SIZE 0x20000
#define STATE_MAX (1 << 20)

typedef struct Snapshot {
  uint8_t wram[WRAM_SIZE];
  uint16_t vram[0x8000];
  uint16_t cgram[0x100];
  uint16_t oam[0x100];
  uint8_t high_oam[0x20];
  uint8_t logical;
} Snapshot;

static SnesCompareConfig s_cfg;
static bool s_on;
static uint8_t *s_state;
static int s_state_size;
static Snapshot *s_ref;
static uint8_t s_ignore[WRAM_SIZE / 8];
static uint8_t s_mask[WRAM_SIZE / 8]; /* do quadro atual (frame_mask) */
static uint8_t *s_before;             /* WRAM no início do quadro (frame_mask) */
static uint32_t *s_addr_hits; /* divergências por endereço de WRAM */
static unsigned long s_frames, s_diff_frames, s_lag_frames, s_vram_frames, s_oam_frames,
    s_cgram_frames;
static int s_reported, s_lag_reported;
static uint32_t s_ref_pc; /* PC da CPU no fim do quadro de referência */
static long s_first_diff_frame = -1;

static bool ignored(uint32_t i) { return ((s_ignore[i >> 3] | s_mask[i >> 3]) >> (i & 7)) & 1; }

void snes_compare_mark(uint8_t *ignore, uint32_t first, uint32_t last) {
  for (uint32_t x = first; x <= last; x++) {
    if (x < 0x7E0000 || x > 0x7FFFFF) continue;
    uint32_t i = x - 0x7E0000;
    ignore[i >> 3] |= (uint8_t)(1u << (i & 7));
  }
}

static void parse_ignore(const char *spec) {
  memset(s_ignore, 0, sizeof(s_ignore));
  if (!spec) return;
  const char *p = spec;
  while (*p) {
    char *end;
    unsigned long a = strtoul(p, &end, 16);
    unsigned long b = a;
    if (end == p) break;
    p = end;
    if (*p == '-') {
      b = strtoul(p + 1, &end, 16);
      p = end;
    }
    for (unsigned long x = a; x <= b; x++) {
      if (x < 0x7E0000 || x > 0x7FFFFF) continue;
      uint32_t i = (uint32_t)(x - 0x7E0000);
      s_ignore[i >> 3] |= (uint8_t)(1u << (i & 7));
    }
    while (*p == ',' || *p == ' ') p++;
  }
}

bool snes_compare_init(const SnesCompareConfig *cfg) {
  s_cfg = *cfg;
  if (s_cfg.max_report <= 0) s_cfg.max_report = 20;
  s_state = (uint8_t *)malloc(STATE_MAX);
  s_ref = (Snapshot *)calloc(1, sizeof(Snapshot));
  s_addr_hits = (uint32_t *)calloc(WRAM_SIZE, sizeof(uint32_t));
  s_before = (uint8_t *)malloc(WRAM_SIZE);
  if (!s_state || !s_ref || !s_addr_hits || !s_before) return false;
  parse_ignore(s_cfg.ignore);
  s_on = true;
  fprintf(stderr, "frame_compare: ligado (ignorando: %s)\n",
          s_cfg.ignore && *s_cfg.ignore ? s_cfg.ignore : "nada");
  return true;
}

static void take(Snes *s, Snapshot *out) {
  memcpy(out->wram, s->ram, WRAM_SIZE);
  memcpy(out->vram, s->ppu->vram, sizeof(out->vram));
  memcpy(out->cgram, s->ppu->cgram, sizeof(out->cgram));
  memcpy(out->oam, s->ppu->oam, sizeof(out->oam));
  memcpy(out->high_oam, s->ppu->highOam, sizeof(out->high_oam));
  out->logical = s_cfg.logical_frame_addr
                     ? s->ram[(s_cfg.logical_frame_addr - 0x7E0000) & (WRAM_SIZE - 1)]
                     : 0;
}

void snes_compare_before_frame(void) {
  if (!s_on) return;
  Snes *s = snesrecomp_get_snes();
  if (!s) return;
  s_state_size = snes_saveState(s, s_state);
  memcpy(s_before, s->ram, WRAM_SIZE);
  bool (*hook)(Cpu *) = g_cpuRecompHook;
  g_cpuRecompHook = NULL; /* só a ROM original */
  snes_runFrame(s);
  g_cpuRecompHook = hook;
  take(s, s_ref);
  s_ref_pc = ((uint32_t)s->cpu->k << 16) | s->cpu->pc;
  if (!snes_loadState(s, s_state, s_state_size)) {
    fprintf(stderr, "frame_compare: falha ao restaurar o estado\n");
    abort();
  }
}

bool snes_compare_after_frame(void) {
  if (!s_on) return true;
  Snes *s = snesrecomp_get_snes();
  if (!s) return true;
  s_frames++;
  static Snapshot cur;
  take(s, &cur);

  bool done_rom = !s_cfg.frame_done || s_cfg.frame_done(s_ref->wram);
  bool done_rec = !s_cfg.frame_done || s_cfg.frame_done(cur.wram);
  if (cur.logical != s_ref->logical || !done_rom || !done_rec) {
    /* Só um lado atrasado: detalha os primeiros (um travamento aparece aqui). */
    if ((done_rom != done_rec || cur.logical != s_ref->logical) && s_lag_reported < s_cfg.max_report) {
      s_lag_reported++;
      fprintf(stderr, "LAG quadro=%u lógico rom=%02X recomp=%02X terminou rom=%d recomp=%d "
              "pc rom=$%06X recomp=$%06X\n", (unsigned)s->frames, s_ref->logical, cur.logical,
              done_rom, done_rec, (unsigned)s_ref_pc,
              (unsigned)(((uint32_t)s->cpu->k << 16) | s->cpu->pc));
    }
    /* Um lado terminou um quadro lógico a mais que o outro, ou parou no
     * meio do trabalho (lag): a comparação deste quadro não faz sentido. */
    s_lag_frames++;
    return true;
  }

  memset(s_mask, 0, sizeof(s_mask));
  if (s_cfg.frame_mask) s_cfg.frame_mask(s_ref->wram, cur.wram, s_before, s_mask);

  unsigned wram_n = 0;
  uint32_t first = 0;
  for (uint32_t i = 0; i < WRAM_SIZE; i++) {
    if (cur.wram[i] != s_ref->wram[i] && !ignored(i)) {
      if (!wram_n) first = i;
      wram_n++;
      s_addr_hits[i]++;
    }
  }
  unsigned vram_n = 0, cg_n = 0, oam_n = 0;
  uint32_t vram_first = 0;
  for (uint32_t i = 0; i < 0x8000; i++)
    if (cur.vram[i] != s_ref->vram[i]) {
      if (!vram_n) vram_first = i;
      vram_n++;
    }
  for (uint32_t i = 0; i < 0x100; i++) cg_n += cur.cgram[i] != s_ref->cgram[i];
  for (uint32_t i = 0; i < 0x100; i++) oam_n += cur.oam[i] != s_ref->oam[i];
  for (uint32_t i = 0; i < 0x20; i++) oam_n += cur.high_oam[i] != s_ref->high_oam[i];

  /* MMX_CMP_DUMP="1776,3356": grava a WRAM dos dois lados nesses quadros
   * (cmp_<quadro>_rom.bin e cmp_<quadro>_recomp.bin no diretório corrente). */
  static const char *dump = (const char *)1;
  if (dump == (const char *)1) dump = getenv("MMX_CMP_DUMP");
  if (dump) {
    char key[16];
    snprintf(key, sizeof(key), "%u", (unsigned)s->frames);
    for (const char *p = strstr(dump, key); p; p = strstr(p + 1, key)) {
      bool start = p == dump || p[-1] == ',';
      bool end = p[strlen(key)] == 0 || p[strlen(key)] == ',';
      if (!start || !end) continue;
      char name[64];
      snprintf(name, sizeof(name), "cmp_%s_rom.bin", key);
      FILE *f = fopen(name, "wb");
      if (f) { fwrite(s_ref->wram, 1, WRAM_SIZE, f); fclose(f); }
      snprintf(name, sizeof(name), "cmp_%s_recomp.bin", key);
      f = fopen(name, "wb");
      if (f) { fwrite(cur.wram, 1, WRAM_SIZE, f); fclose(f); }
      break;
    }
  }

  if (!wram_n && !vram_n && !cg_n && !oam_n) return true;
  s_diff_frames++;
  s_vram_frames += vram_n != 0;
  s_oam_frames += oam_n != 0;
  s_cgram_frames += cg_n != 0;
  if (s_first_diff_frame < 0) s_first_diff_frame = (long)s->frames;
  if (s_reported < s_cfg.max_report) {
    s_reported++;
    fprintf(stderr, "CMP quadro=%u lógico=%02X wram=%u", (unsigned)s->frames, cur.logical, wram_n);
    if (wram_n)
      fprintf(stderr, " (1o $%06X: rom=%02X recomp=%02X)", (unsigned)(0x7E0000 + first),
              s_ref->wram[first], cur.wram[first]);
    fprintf(stderr, " vram=%u", vram_n);
    if (vram_n)
      fprintf(stderr, " (1a palavra $%04X: rom=%04X recomp=%04X)", (unsigned)vram_first,
              s_ref->vram[vram_first], cur.vram[vram_first]);
    fprintf(stderr, " oam=%u cgram=%u\n", oam_n, cg_n);
  }
  return !s_cfg.stop_on_diff;
}

void snes_compare_report(void) {
  if (!s_on) return;
  fprintf(stderr,
          "frame_compare: %lu quadros, %lu divergentes (vram %lu, oam %lu, cgram %lu), "
          "%lu com lag (não comparados); primeiro divergente: %ld\n",
          s_frames, s_diff_frames, s_vram_frames, s_oam_frames, s_cgram_frames, s_lag_frames,
          s_first_diff_frame);
  /* Endereços de WRAM que mais divergem, agrupados em faixas contíguas. */
  int shown = 0;
  for (uint32_t i = 0; i < WRAM_SIZE && shown < 40;) {
    if (!s_addr_hits[i]) {
      i++;
      continue;
    }
    uint32_t j = i;
    uint32_t maxh = 0;
    while (j < WRAM_SIZE && s_addr_hits[j]) {
      if (s_addr_hits[j] > maxh) maxh = s_addr_hits[j];
      j++;
    }
    fprintf(stderr, "frame_compare: $%06X-$%06X divergiu em até %u quadros\n",
            (unsigned)(0x7E0000 + i), (unsigned)(0x7E0000 + j - 1), maxh);
    shown++;
    i = j;
  }
}

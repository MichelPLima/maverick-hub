/*
 * psx-run: roda um disco de PlayStation no backend do hub, sem janela, para
 * desenvolver e testar.
 *
 *   psx-run <disco.cue|disco.bin|programa.exe> [opções]
 *     --frames N           quantos quadros rodar (600)
 *     --pad arquivo        roteiro de controle (core/input/pad_script.h)
 *     --press "texto"      o mesmo, na linha de comando
 *     --shot N[-M[/P]]:prefixo  PNG da tela nos quadros (de P em P)
 *     --vram N:arquivo     PNG da VRAM inteira no quadro N
 *     --wav arquivo        grava o som
 *     --save N:arquivo     estado no fim do quadro N
 *     --load arquivo       começa de um estado
 *     --ram N:arquivo      RAM (2 MB) no fim do quadro N
 *     --card arquivo       memory card 1 (criado se não existir)
 *     --coverage arquivo   endereços dos blocos que rodaram
 *     --hash N             resumo do estado a cada N quadros
 *     --native 1           usa o código gerado (games/mmx4/gen)
 *     --compare 1          roda também no interpretador e para na primeira
 *                          diferença de estado (sai com 3)
 *     --log bios,cd,irq
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "input/pad_script.h"
#include "psx.h"
#include "psx_disc.h"
#include "util/fs.h"

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include "stb_image_write.h"
#ifdef _MSC_VER
#pragma warning(pop)
#endif

static const char *const k_names[PSX_BUTTON_COUNT] = {"SELECT", "L3", "R3", "START", "UP", "RIGHT", "DOWN", "LEFT",
                                                      "L2", "R2", "L1", "R1", "TRIANGLE", "CIRCLE", "CROSS", "SQUARE"};

typedef struct At {
  long from, to, step;
  const char *path;
} At;
#define MAX_AT 32
static At s_shot[MAX_AT], s_vram[MAX_AT], s_save[MAX_AT], s_ram[MAX_AT];
static int n_shot, n_vram, n_save, n_ram;

static bool parse_at(At *list, int *n, const char *s) {
  char *end;
  if (*n == MAX_AT) return false;
  At *a = &list[*n];
  a->from = a->to = strtol(s, &end, 10);
  a->step = 1;
  if (*end == '-') a->to = strtol(end + 1, &end, 10);
  if (*end == '/') a->step = strtol(end + 1, &end, 10);
  if (*end != ':' || a->step < 1) return false;
  a->path = end + 1;
  (*n)++;
  return true;
}
static bool hits(const At *a, long f) { return f >= a->from && f <= a->to && (f - a->from) % a->step == 0; }

static uint32_t s_img[640 * 512];
static void shot(const Psx *p, const char *prefix, long frame) {
  char path[1024];
  int w, h;
  psx_gpu_display_size(p, &w, &h);
  psx_gpu_display(p, s_img, w);
  snprintf(path, sizeof(path), "%s_%05ld.png", prefix, frame);
  if (!stbi_write_png(path, w, h, 4, s_img, w * 4)) fprintf(stderr, "não gravei %s\n", path);
}
static void vram_png(const Psx *p, const char *path) {
  uint8_t *o = (uint8_t *)malloc(PSX_VRAM_W * PSX_VRAM_H * 3);
  if (!o) return;
  for (int i = 0; i < PSX_VRAM_W * PSX_VRAM_H; i++) {
    uint16_t c = p->vram[i];
    o[i * 3] = (uint8_t)((c & 31) << 3);
    o[i * 3 + 1] = (uint8_t)(((c >> 5) & 31) << 3);
    o[i * 3 + 2] = (uint8_t)(((c >> 10) & 31) << 3);
  }
  stbi_write_png(path, PSX_VRAM_W, PSX_VRAM_H, 3, o, PSX_VRAM_W * 3);
  free(o);
}

static uint64_t hash(const void *data, size_t n) {
  const uint8_t *b = (const uint8_t *)data;
  uint64_t h = 0xCBF29CE484222325ull, w;
  for (size_t i = 0; i + 8 <= n; i += 8) {
    memcpy(&w, b + i, 8);
    h = (h ^ w) * 0x100000001B3ull;
    h ^= h >> 29;
  }
  return h;
}

static void tty(const char *text) { fputs(text, stdout); }

static FILE *s_wav;
static uint32_t s_wav_frames;
static void wav_header(void) {
  uint32_t bytes = s_wav_frames * 4, v;
  uint8_t h[44] = "RIFF....WAVEfmt \20\0\0\0\1\0\2\0";
  v = bytes + 36;
  memcpy(h + 4, &v, 4);
  v = 44100;
  memcpy(h + 24, &v, 4);
  v = 44100 * 4;
  memcpy(h + 28, &v, 4);
  h[32] = 4;
  h[34] = 16;
  memcpy(h + 36, "data", 4);
  memcpy(h + 40, &bytes, 4);
  fseek(s_wav, 0, SEEK_SET);
  fwrite(h, 1, 44, s_wav);
}

#ifdef MMX4_HAS_GEN
void mmx4_gen_register(PsxBlockFn *t);
#endif

/* --- comparador: código gerado × interpretador --------------------------------- */

static const struct {
  const char *name;
  size_t at, size;
} k_fields[] = {
#define F(f) {#f, offsetof(Psx, f), sizeof(((Psx *)0)->f)}
    F(r),       F(hi),      F(lo),       F(pc),       F(sr),        F(cause), F(epc),   F(cycles), F(next_event),
    F(gte_d),   F(gte_c),   F(ram),      F(scratch),  F(vram),      F(card),  F(istat), F(imask),  F(ev_time),
    F(spu_ram), F(timer),   F(dma),      F(dicr),     F(sio),       F(gpu),   F(spu),   F(cd),     F(mdec),
    F(k),       F(frame),   F(frame_start),
#undef F
};

static void show_diffs(const Psx *a, const Psx *b) {
  const uint8_t *x = (const uint8_t *)a, *y = (const uint8_t *)b;
  int shown = 0;
  for (size_t i = 0; i < PSX_STATE_BYTES && shown < 24; i += 4) {
    uint32_t u, v;
    memcpy(&u, x + i, 4);
    memcpy(&v, y + i, 4);
    if (u == v) continue;
    const char *name = "?";
    size_t at = 0;
    for (size_t k = 0; k < sizeof(k_fields) / sizeof(k_fields[0]); k++)
      if (i >= k_fields[k].at && i < k_fields[k].at + k_fields[k].size) name = k_fields[k].name, at = k_fields[k].at;
    printf("  %s+%zX: gerado %08X, interpretador %08X\n", name, i - at, u, v);
    shown++;
  }
}

/* Refaz o quadro passo a passo a partir de before e mostra a primeira chamada
 * gerada que deu um estado diferente. */
static void find_divergence(Psx *nat, Psx *ref, const uint8_t *before) {
  memcpy(nat, before, PSX_STATE_BYTES);
  memcpy(ref, before, PSX_STATE_BYTES);
  psx_begin_frame(nat);
  psx_begin_frame(ref);
  while (!nat->host.frame_done) {
    uint32_t pc = nat->pc, ra = nat->r[31];
    psx_step(nat);
    while (ref->cycles < nat->cycles && !ref->host.frame_done) psx_step(ref);
    /* passos sem ciclos (aparelhos, kernel) */
    for (int i = 0; i < 8 && memcmp(nat, ref, PSX_STATE_BYTES) != 0 && ref->cycles == nat->cycles; i++) psx_step(ref);
    if (memcmp(nat->r, ref->r, sizeof(nat->r)) != 0 || nat->cycles != ref->cycles || nat->pc != ref->pc ||
        memcmp(nat->ram, ref->ram, PSX_RAM_SIZE) != 0) {
      printf("primeira diferença: bloco %08X (ra %08X), agora em %08X e %08X\n", pc, ra, nat->pc, ref->pc);
      show_diffs(nat, ref);
      return;
    }
  }
  printf("o passo a passo não achou a diferença\n");
}

static const char *s_card_path;
static bool s_card_dirty;
static void card_changed(int slot) {
  if (slot == 0) s_card_dirty = true;
}

int main(int argc, char **argv) {
  const char *disc_path = NULL, *load = NULL, *coverage = NULL;
  long frames = 600, hash_every = 0;
  bool native = false, compare = false;
  int result = 0;
  Psx *p = (Psx *)calloc(1, sizeof(Psx));
  if (!p) return 1;
  for (int i = 1; i < argc; i++) {
    const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : "";
    bool ok = true;
    if (a[0] != '-') {
      disc_path = a;
      continue;
    }
    i++;
    if (!strcmp(a, "--frames")) frames = atol(v);
    else if (!strcmp(a, "--pad")) ok = pad_script_load(v, k_names, PSX_BUTTON_COUNT);
    else if (!strcmp(a, "--press")) ok = pad_script_parse(v, k_names, PSX_BUTTON_COUNT);
    else if (!strcmp(a, "--shot")) ok = parse_at(s_shot, &n_shot, v);
    else if (!strcmp(a, "--vram")) ok = parse_at(s_vram, &n_vram, v);
    else if (!strcmp(a, "--save")) ok = parse_at(s_save, &n_save, v);
    else if (!strcmp(a, "--ram")) ok = parse_at(s_ram, &n_ram, v);
    else if (!strcmp(a, "--load")) load = v;
    else if (!strcmp(a, "--card")) s_card_path = v;
    else if (!strcmp(a, "--coverage")) coverage = v;
    else if (!strcmp(a, "--hash")) hash_every = atol(v);
    else if (!strcmp(a, "--native")) native = atoi(v) != 0;
    else if (!strcmp(a, "--compare")) native = compare = atoi(v) != 0;
    else if (!strcmp(a, "--wav")) ok = (s_wav = fs_fopen(v, "wb")) != NULL;
    else if (!strcmp(a, "--log")) {
      p->host.log_bios = strstr(v, "bios") != NULL;
      p->host.log_cd = strstr(v, "cd") != NULL;
      p->host.log_irq = strstr(v, "irq") != NULL;
    } else ok = false;
    if (!ok) {
      fprintf(stderr, "opção inválida: %s %s\n", a, v);
      return 2;
    }
  }
  if (!disc_path) {
    fprintf(stderr, "uso: psx-run <disco> [opções] (ver tools/psx-run/main.c)\n");
    return 2;
  }
  p->host.tty = tty;
  p->host.card_changed = card_changed;
  p->card_present[0] = true;
  psx_card_format(p->card[0]);
  if (s_card_path) {
    size_t n;
    uint8_t *c = fs_read_all(s_card_path, &n, PSX_CARD_SIZE);
    if (c && n == PSX_CARD_SIZE) memcpy(p->card[0], c, n);
    free(c);
  }
  psx_reset(p);
  PsxDisc *disc = psx_disc_open(disc_path);
  if (disc) {
    char exe[64];
    p->host.read_sector = psx_disc_read;
    p->host.user = disc;
    p->host.sectors = psx_disc_sectors(disc);
    if (!psx_boot_disc(p, exe, sizeof(exe))) {
      fprintf(stderr, "o disco não tem um executável\n");
      return 1;
    }
    printf("%s: pc %08X\n", exe, p->pc);
  } else {
    size_t n;
    uint8_t *exe = fs_read_all(disc_path, &n, PSX_RAM_SIZE + 0x800);
    if (!exe || !psx_load_exe(p, exe, n)) {
      fprintf(stderr, "não abri %s\n", disc_path);
      return 1;
    }
    free(exe);
  }
  if (load) {
    size_t n;
    uint8_t *s = fs_read_all(load, &n, PSX_STATE_BYTES);
    if (!s || n != PSX_STATE_BYTES) {
      fprintf(stderr, "estado inválido: %s\n", load);
      return 1;
    }
    memcpy(p, s, n);
    free(s);
  }
  if (coverage) p->host.coverage = (uint8_t *)calloc(1, PSX_RAM_SIZE / 4);
  if (s_wav) wav_header();
  if (native) {
#ifdef MMX4_HAS_GEN
    PsxBlockFn *table = (PsxBlockFn *)calloc(PSX_RAM_SIZE / 4, sizeof(PsxBlockFn));
    if (!table) return 1;
    mmx4_gen_register(table);
    p->host.native = table;
#else
    fprintf(stderr, "sem código gerado neste build\n");
    return 2;
#endif
  }
  Psx *ref = NULL;
  uint8_t *before = NULL;
  if (compare) {
    ref = (Psx *)malloc(sizeof(Psx));
    before = (uint8_t *)malloc(PSX_STATE_BYTES);
    if (!ref || !before) return 1;
    memcpy(ref, p, sizeof(Psx));
    ref->host.native = NULL;
    ref->host.tty = NULL;
    ref->host.card_changed = NULL;
  }

  while ((long)p->frame < frames) {
    p->buttons[0] = (uint16_t)pad_script_held((int)p->frame + 1);
    if (ref) {
      memcpy(before, p, PSX_STATE_BYTES);
      ref->buttons[0] = p->buttons[0];
      psx_run_frame(ref);
    }
    psx_run_frame(p);
    long f = (long)p->frame;
    if (ref && (memcmp(p, ref, PSX_STATE_BYTES) != 0 || p->host.audio_frames != ref->host.audio_frames ||
                memcmp(p->host.audio, ref->host.audio, (size_t)p->host.audio_frames * 4) != 0)) {
      printf("quadro %ld: estado diferente\n", f);
      show_diffs(p, ref);
      find_divergence(p, ref, before);
      result = 3;
      break;
    }
    if (s_wav) {
      fwrite(p->host.audio, 4, (size_t)p->host.audio_frames, s_wav);
      s_wav_frames += (uint32_t)p->host.audio_frames;
    }
    for (int i = 0; i < n_shot; i++)
      if (hits(&s_shot[i], f)) shot(p, s_shot[i].path, f);
    for (int i = 0; i < n_vram; i++)
      if (hits(&s_vram[i], f)) vram_png(p, s_vram[i].path);
    for (int i = 0; i < n_save; i++)
      if (hits(&s_save[i], f)) fs_write_all(s_save[i].path, p, PSX_STATE_BYTES);
    for (int i = 0; i < n_ram; i++)
      if (hits(&s_ram[i], f)) fs_write_all(s_ram[i].path, p->ram, PSX_RAM_SIZE);
    if (hash_every && f % hash_every == 0) printf("quadro %ld: %016llx\n", f, (unsigned long long)hash(p, PSX_STATE_BYTES));
  }
  printf("fim: quadro %llu, pc %08X, %llu blocos interpretados, %llu nativos\n", (unsigned long long)p->frame, p->pc,
         (unsigned long long)p->host.interp_blocks, (unsigned long long)p->host.native_blocks);
  if (ref && !result) printf("comparação: 0 divergências em %llu quadros\n", (unsigned long long)p->frame);
  if (coverage) {
    FILE *f = fs_fopen(coverage, "w");
    if (f) {
      for (uint32_t i = 0; i < PSX_RAM_SIZE / 4; i++)
        if (p->host.coverage[i]) fprintf(f, "%08X\n", 0x80000000u + i * 4);
      fclose(f);
    }
  }
  if (s_card_path && s_card_dirty) fs_write_all(s_card_path, p->card[0], PSX_CARD_SIZE);
  if (s_wav) {
    wav_header();
    fclose(s_wav);
  }
  psx_disc_close(disc);
  return result;
}

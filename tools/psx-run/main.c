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

static const char *s_card_path;
static bool s_card_dirty;
static void card_changed(int slot) {
  if (slot == 0) s_card_dirty = true;
}

int main(int argc, char **argv) {
  const char *disc_path = NULL, *load = NULL, *coverage = NULL;
  long frames = 600, hash_every = 0;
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

  while ((long)p->frame < frames) {
    p->buttons[0] = (uint16_t)pad_script_held((int)p->frame + 1);
    psx_run_frame(p);
    long f = (long)p->frame;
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
  return 0;
}

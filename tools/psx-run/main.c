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
 *     --ram N:arquivo      RAM (2 MB) no fim do quadro N, e depois o scratchpad
 *     --card arquivo       memory card 1 (criado se não existir)
 *     --poke N[-M[/P]]:endereço=valor[,endereço=valor...]
 *                          escreve na RAM antes dos quadros pedidos; 2, 4 ou 8
 *                          dígitos hexadecimais escrevem 1, 2 ou 4 bytes
 *     --monkey N:semente   do quadro N em diante aperta botões sozinho, sempre
 *                          do mesmo jeito para a mesma semente
 *     --coverage arquivo   endereços dos blocos que rodaram
 *     --hash N             resumo do estado a cada N quadros
 *     --native 1           usa o código gerado (games/<jogo>/gen)
 *     --compare 1          roda também no interpretador e para na primeira
 *                          diferença de estado (sai com 3)
 *     --compare-from N     o mesmo, comparando só do quadro N em diante
 *     --audit 1            a cada quadro, confere que as rotinas geradas em uso
 *                          ainda são as que estão na RAM (sai com 4)
 *     --patch arquivo      tradução ou mod em PPF ou xdelta, aplicado ao disco
 *     --patch-cache arquivo  onde guardar o disco feito do xdelta
 *     --disc-hash 1        só escreve o SHA-256 do disco como o jogo o lê
 *     --wide N             margem de widescreen de N pixels
 *     --wide-objects 0     com --wide, objetos nascem e somem como no original
 *     --mid 1              desenha também o quadro do meio; --shot grava os dois
 *     --mid-check N[-M[/P]]:prefixo  com --mid, conta no quadro do meio os
 *                          pixels que não existem ali perto no quadro anterior
 *                          nem no atual; grava os três quando passam de 60
 *     --marks 1            faz o mapa do brilho (psx_glow.h); --shot grava ao lado
 *                          um _mapa.png com o que é cada pixel
 *     --objects prefixo    recorta cada tipo de objeto que aparece (lista, tipo,
 *                          subtipo e o que ele é para o brilho)
 *     --hud center         com --wide, o HUD no lugar original
 *     --difficulty nome    a opção mmx4.difficulty ou mmx5.difficulty
 *     --fix all|nome[,nome...]  correções do X6 (games/mmx6/src/mmx6_fix.h)
 *     --reform all|nome[,nome...]  partes refeitas do X6 (games/mmx6/src/mmx6_reform.h)
 *     --watch endereço[,endereço...]  escreve os bytes a cada mudança
 *     --trace endereço[,endereço...]  escreve cada chamada (a0 a a3, ra); com
 *                          --native, só as que passam pelo laço
 *     --log bios,cd,irq
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "input/pad_script.h"
#include "mmx4_glow.h"
#include "mmx5_glow.h"
#include "mmx4_install.h"
#include "mmx5_install.h"
#include "mmx6_install.h"
#include "psx.h"
#include "psx_disc.h"
#include "psx_gen.h"
#include "psx_scene.h"
#include "xps_diff.h"
#include "util/fs.h"
#include "util/png.h"
#include "util/sha256.h"

static const char *const k_names[PSX_BUTTON_COUNT] = {"SELECT", "L3", "R3", "START", "UP", "RIGHT", "DOWN", "LEFT",
                                                      "L2", "R2", "L1", "R1", "TRIANGLE", "CIRCLE", "CROSS", "SQUARE"};

typedef struct At {
  long from, to, step;
  const char *path;
} At;
#define MAX_AT 32
static At s_shot[MAX_AT], s_vram[MAX_AT], s_save[MAX_AT], s_ram[MAX_AT], s_poke[MAX_AT], s_monkey[MAX_AT],
    s_mid_check[MAX_AT];
static int s_wide;
static bool s_wide_objects = true;
static bool s_mid, s_marks, s_audit;
static const char *s_objects; /* prefixo */
static int n_shot, n_vram, n_save, n_ram, n_poke, n_monkey, n_mid_check;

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

static void write_ram(const Psx *p, const char *path) {
  FILE *f = fs_fopen(path, "wb");
  if (!f) return;
  fwrite(p->ram, 1, PSX_RAM_SIZE, f);
  fwrite(p->scratch, 1, sizeof(p->scratch), f);
  fclose(f);
}

static bool poke(Psx *p, const char *s) {
  while (*s) {
    char *end;
    uint32_t at = (uint32_t)strtoul(s, &end, 16) & (PSX_RAM_SIZE - 1);
    if (*end != '=') return false;
    const char *v = end + 1;
    uint32_t value = (uint32_t)strtoul(v, &end, 16);
    size_t digits = (size_t)(end - v);
    if ((digits != 2 && digits != 4 && digits != 8) || at + digits / 2 > PSX_RAM_SIZE) return false;
    memcpy(p->ram + at, &value, digits / 2);
    s = *end == ',' ? end + 1 : end;
    if (*end && *end != ',') return false;
  }
  return true;
}

/* Anda quase sempre para a direita, atirando, pulando e correndo. */
static uint32_t monkey_buttons(long frame) {
  static uint32_t seed, held;
  static long until;
  if (!n_monkey || frame < s_monkey[0].from) return 0;
  if (!seed) seed = (uint32_t)strtoul(s_monkey[0].path, NULL, 0) * 2654435761u | 1;
  if (frame >= until) {
#define ROLL(n) ((seed = seed * 1664525u + 1013904223u) >> 16) % (n)
    uint32_t way = ROLL(10);
    held = way < 7 ? 1u << PSX_RIGHT : way < 9 ? 1u << PSX_LEFT : 0;
    if (ROLL(12) == 0) held |= 1u << PSX_UP;
    else if (ROLL(12) == 0) held |= 1u << PSX_DOWN;
    if (ROLL(2)) held |= 1u << PSX_CROSS;
    if (ROLL(3) == 0) held |= 1u << PSX_CIRCLE;
    if (ROLL(3) == 0) held |= 1u << PSX_TRIANGLE;
    if (ROLL(40) == 0) held |= 1u << PSX_R1;
    until = frame + 6 + ROLL(30);
#undef ROLL
  }
  /* o tiro em toques curtos, com carga de vez em quando */
  uint32_t shoot = (frame % 240) < 150 ? (frame % 8) < 4 : 1;
  return held | (shoot ? 1u << PSX_SQUARE : 0);
}

#define MAX_WATCH 128
static uint32_t s_watch[MAX_WATCH];
static int n_watch;

static bool parse_watch(const char *s) {
  while (*s) {
    char *end;
    if (n_watch == MAX_WATCH) return false;
    s_watch[n_watch++] = (uint32_t)strtoul(s, &end, 16) & (PSX_RAM_SIZE - 1);
    if (*end && *end != ',') return false;
    s = *end ? end + 1 : end;
  }
  return n_watch > 0;
}
static void watch(const Psx *p, long frame) {
  static uint8_t last[MAX_WATCH];
  static bool started;
  for (int i = 0; i < n_watch; i++) {
    uint8_t v = p->ram[s_watch[i]];
    if (started && v == last[i]) continue;
    printf("quadro %ld: %08X = %02X\n", frame, 0x80000000u + s_watch[i], v);
    last[i] = v;
  }
  started = true;
}

static uint32_t s_img[640 * 512], s_native[640 * 512];

/* Com --wide: o meio da imagem larga é a tela do console, menos o HUD
 * deslocado e o que as melhorias põem na tela. Devolve os pixels diferentes. */
static long wide_diff(const Psx *p) {
  int w, h, nw, nh;
  long n = 0;
  psx_scene_image(p, PSX_VIEW_FULL, s_img, &w, &h);
  psx_gpu_display_size(p, &nw, &nh);
  psx_gpu_display(p, s_native, nw);
  for (int y = 0; y < h; y++)
    for (int x = 0; x < nw; x++) n += s_img[y * w + (w - nw) / 2 + x] != s_native[y * nw + x];
  return n;
}

/* --- os jogos conhecidos, pelo executável do disco -------------------------------- */

#ifdef MMX4_HAS_GEN
extern const PsxGenCode mmx4_gen_code;
#define MMX4_CODE &mmx4_gen_code
#else
#define MMX4_CODE NULL
#endif
#ifdef MMX5_HAS_GEN
extern const PsxGenCode mmx5_gen_code;
#define MMX5_CODE &mmx5_gen_code
#else
#define MMX5_CODE NULL
#endif
#ifdef MMX6_HAS_GEN
extern const PsxGenCode mmx6_gen_code;
#define MMX6_CODE &mmx6_gen_code
#else
#define MMX6_CODE NULL
#endif

/* Listas de objetos do jogo, para --objects. */
typedef struct ObjectList {
  uint32_t from, to;
  const char *name;
} ObjectList;
static const ObjectList k_mmx4_lists[] = {
    {0x13BED0, 0x13DC10, "inimigo"}, {0x13E470, 0x13E510, "carga"},  {0x13E510, 0x13F310, "visual"},
    {0x13F328, 0x1406A8, "tiro"},    {0x1406F8, 0x1410B8, "arma"},   {0x1435B0, 0x1441B0, "figura"},
    {0x1418C8, 0x1419AC, "jogador"}, {0x141AB0, 0x141BD0, "rastro"}, {0x165A30, 0x166BB0, "item"},
    {0x173A30, 0x173B00, "montaria"}, {0x173CA0, 0x1754A0, "misc"}, {0, 0, NULL}};
static const ObjectList k_mmx5_lists[] = {
    {0x092090, 0x093DD0, "inimigo"}, {0x0942A8, 0x094348, "carga"},   {0x094398, 0x096D98, "visual"},
    {0x096D98, 0x098118, "tiro"},    {0x098120, 0x099490, "arma"},    {0x09F9A0, 0x0A11A0, "figura"},
    {0x09A0A0, 0x09A1F8, "jogador"}, {0x0C6A10, 0x0C9310, "item"},    {0x0D1E70, 0x0D1F28, "montaria"},
    {0x0D1F40, 0x0D4F40, "misc"},    {0, 0, NULL}};

static const ObjectList k_mmx6_lists[] = {{0, 0, NULL}};

typedef struct Game {
  const char *exe;
  const PsxGenCode *code;
  void (*install)(PsxBlockFn *table);
  const PsxGlowGame *glow;
  const ObjectList *lists;
} Game;
static const Game k_games[] = {{"SLUS_005.61", MMX4_CODE, mmx4_install, &g_mmx4_glow, k_mmx4_lists},
                               {"SLUS_013.34", MMX5_CODE, mmx5_install, &g_mmx5_glow, k_mmx5_lists},
                               {"SLUS_013.95", MMX6_CODE, mmx6_install, NULL, k_mmx6_lists}};
static const Game *s_game; /* NULL: outro disco ou um executável solto */

/* --- mapa do brilho ------------------------------------------------------------- */

static uint8_t s_codes[640 * 512];
static PsxGlowInfo s_info;

static bool read_marks(const Psx *p) {
  if (!psx_scene_marks(p, PSX_VIEW_FULL, s_codes)) return false;
  s_game->glow->info(p, &s_info);
  return true;
}

static void marks_png(const Psx *p, const char *path, int w, int h) {
  static const uint32_t k_colors[PSX_GLOW_KINDS] = {
      0xFF000000u, 0xFFFFFF00u, 0xFFFF80FFu, 0xFF0000FFu, 0xFF00FF00u, 0xFF00A0FFu, 0xFFFFFFFFu,
      0xFFB0B0B0u, 0xFF406080u, 0xFF803030u, 0xFF40A0A0u};
  static uint32_t img[640 * 512];
  if (!read_marks(p)) return;
  for (int i = 0; i < w * h; i++) {
    uint8_t c = s_codes[i];
    img[i] = k_colors[s_info.kind[c]];
    if (s_info.scenery[c].low || s_info.scenery[c].glow) img[i] = 0xFF00FFFFu;
    else if (c >= 1 && c <= 6) img[i] += (uint32_t)((c - 1) % 3) * 0x202020u + (c > 3 ? 0x003000u : 0u);
  }
  png_write_rgba(path, img, w, h);
}

/* Um tipo de objeto: o maior recorte visto. */
#define CROP 96
typedef struct Seen {
  char name[32];
  int count, w, h;
  uint32_t img[CROP * CROP];
} Seen;
static Seen *s_seen;
static int n_seen;

static void object_name(const Psx *p, uint32_t key, int kind, char *out, size_t n) {
  uint32_t at = key >> 8 & 0x1FFFFFu;
  char other[16];
  const char *list = other;
  snprintf(other, sizeof(other), "em%06X_", (unsigned)at);
  for (const ObjectList *l = s_game->lists; l->name; l++)
    if (at >= l->from && at < l->to) list = l->name;
  snprintf(out, n, "%s%02d_%02X_%d", list, (int)(key & 255), p->ram[at + 2], kind);
}

static void see_objects(const Psx *p) {
  static struct {
    int n, x0, y0, x1, y1;
  } box[256];
  int w, h;
  if (!read_marks(p) || !s_info.playing) return;
  psx_scene_image(p, PSX_VIEW_FULL, s_img, &w, &h);
  memset(box, 0, sizeof(box));
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      uint8_t c = s_codes[y * w + x];
      if (!s_info.object[c]) continue;
      if (!box[c].n++) box[c].x0 = box[c].x1 = x, box[c].y0 = box[c].y1 = y;
      if (x < box[c].x0) box[c].x0 = x;
      if (x > box[c].x1) box[c].x1 = x;
      if (y > box[c].y1) box[c].y1 = y;
    }
  for (int c = 0; c < 256; c++) {
    if (!box[c].n) continue;
    char name[32];
    object_name(p, s_info.object[c], s_info.kind[c], name, sizeof(name));
    int k = 0;
    while (k < n_seen && strcmp(s_seen[k].name, name)) k++;
    if (k == n_seen) {
      if (n_seen == 400) continue;
      if (!s_seen) s_seen = (Seen *)calloc(400, sizeof(Seen));
      if (!s_seen) return;
      snprintf(s_seen[n_seen++].name, sizeof(s_seen->name), "%s", name);
    }
    Seen *s = &s_seen[k];
    if (box[c].n < s->count + s->count / 4 + 1) continue;
    s->count = box[c].n;
    /* o objeto claro, com o resto em volta escurecido */
    s->w = box[c].x1 - box[c].x0 + 9 < CROP ? box[c].x1 - box[c].x0 + 9 : CROP;
    s->h = box[c].y1 - box[c].y0 + 9 < CROP ? box[c].y1 - box[c].y0 + 9 : CROP;
    for (int y = 0; y < s->h; y++)
      for (int x = 0; x < s->w; x++) {
        int ix = box[c].x0 - 4 + x, iy = box[c].y0 - 4 + y;
        bool in = ix >= 0 && iy >= 0 && ix < w && iy < h;
        uint32_t v = in ? s_img[iy * w + ix] : 0;
        s->img[y * s->w + x] = in && s_codes[iy * w + ix] == c ? v : 0xFF000000u | (v >> 2 & 0x3F3F3Fu);
      }
  }
}
static void write_objects(void) {
  char path[1024];
  for (int i = 0; i < n_seen; i++) {
    snprintf(path, sizeof(path), "%s_%s.png", s_objects, s_seen[i].name);
    png_write_rgba(path, s_seen[i].img, s_seen[i].w, s_seen[i].h);
  }
}

static void shot(const Psx *p, const char *prefix, long frame) {
  char path[1024];
  int w, h;
  if (s_mid) {
    psx_scene_image(p, PSX_VIEW_MID, s_img, &w, &h);
    snprintf(path, sizeof(path), "%s_%05ld_mid.png", prefix, frame);
    png_write_rgba(path, s_img, w, h);
  }
  psx_scene_image(p, PSX_VIEW_FULL, s_img, &w, &h);
  snprintf(path, sizeof(path), "%s_%05ld.png", prefix, frame);
  png_write_rgba(path, s_img, w, h);
  snprintf(path, sizeof(path), "%s_%05ld_mapa.png", prefix, frame);
  if (s_marks) marks_png(p, path, w, h);
}
/* --- conferência do quadro do meio ------------------------------------------ */

#define NEAR 10 /* pixels: metade do que algo anda num quadro, com folga */
static uint32_t s_before[640 * 512], s_middle[640 * 512];
static uint32_t s_before_serial;
static int s_before_w, s_before_h;
static long s_mid_frames, s_mid_strange, s_mid_bad;

static bool alike(uint32_t a, uint32_t b) {
  for (int i = 0; i < 24; i += 8) {
    int d = (int)(a >> i & 255) - (int)(b >> i & 255);
    if (d > 24 || d < -24) return false;
  }
  return true;
}
static bool found_near(const uint32_t *img, int w, int h, int x, int y, uint32_t c) {
  if (alike(img[y * w + x], c)) return true;
  for (int r = 1; r <= NEAR; r++)
    for (int dy = -r; dy <= r; dy++)
      for (int dx = -r; dx <= r; dx += dy == -r || dy == r ? 1 : 2 * r) {
        int px = x + dx, py = y + dy;
        if (px >= 0 && py >= 0 && px < w && py < h && alike(img[py * w + px], c)) return true;
      }
  return false;
}
static void mid_check(const Psx *p, long frame) {
  bool now = false;
  const char *prefix = NULL;
  for (int i = 0; i < n_mid_check; i++)
    if (hits(&s_mid_check[i], frame)) now = true, prefix = s_mid_check[i].path;
  int w, h;
  uint32_t serial = psx_scene_serial(p);
  psx_scene_image(p, PSX_VIEW_FULL, s_img, &w, &h);
  if (now && serial != s_before_serial && s_before_w == w && s_before_h == h) {
    long n = 0;
    psx_scene_image(p, PSX_VIEW_MID, s_middle, &w, &h);
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++) {
        uint32_t c = s_middle[y * w + x];
        n += !found_near(s_img, w, h, x, y, c) && !found_near(s_before, w, h, x, y, c);
      }
    s_mid_frames++;
    s_mid_strange += n;
    if (n > 60) {
      static const char *const k_part[3] = {"a", "b_mid", "c"};
      const uint32_t *img[3] = {s_before, s_middle, s_img};
      char path[1024];
      s_mid_bad++;
      for (int i = 0; i < 3; i++) {
        snprintf(path, sizeof(path), "%s_%05ld_%05ld_%s.png", prefix, n, frame, k_part[i]);
        png_write_rgba(path, img[i], w, h);
      }
    }
  }
  s_before_serial = serial;
  s_before_w = w;
  s_before_h = h;
  memcpy(s_before, s_img, (size_t)(w * h) * 4);
}

static void vram_png(const Psx *p, const char *path) {
  uint8_t *o = (uint8_t *)malloc(PSX_VRAM_W * PSX_VRAM_H * 4);
  if (!o) return;
  for (int i = 0; i < PSX_VRAM_W * PSX_VRAM_H; i++) {
    uint16_t c = p->vram[i];
    o[i * 4] = (uint8_t)((c & 31) << 3 | c >> 15); /* o bit 15 vai no bit baixo do vermelho */
    o[i * 4 + 1] = (uint8_t)(((c >> 5) & 31) << 3);
    o[i * 4 + 2] = (uint8_t)(((c >> 10) & 31) << 3);
    o[i * 4 + 3] = 255;
  }
  png_write_rgba(path, o, PSX_VRAM_W, PSX_VRAM_H);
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

/* --- comparador: código gerado × interpretador --------------------------------- */

static const struct {
  const char *name;
  size_t at, size;
} k_fields[] = {
#define F(f) {#f, offsetof(Psx, f), sizeof(((Psx *)0)->f)}
    F(r),       F(hi),      F(lo),       F(pc),       F(sr),        F(cause), F(epc),   F(cycles), F(next_event),
    F(gte_d),   F(gte_c),   F(ram),      F(scratch),  F(vram),      F(card),  F(istat), F(imask),  F(ev_time),
    F(spu_ram), F(timer),   F(dma),      F(dicr),     F(sio),       F(sio0),     F(gpu),   F(spu),   F(cd),     F(mdec),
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

/* --- chamadas a um endereço ----------------------------------------------------- */

static uint32_t s_trace[32];
static PsxBlockFn s_traced[32];
static int n_trace;

static bool parse_trace(const char *s) {
  while (*s && n_trace < 32) {
    char *end;
    s_trace[n_trace++] = (uint32_t)strtoul(s, &end, 16);
    if (end == s || (*end && *end != ',')) return false;
    s = *end ? end + 1 : end;
  }
  return !*s;
}
static void on_trace(Psx *p) {
  for (int i = 0; i < n_trace; i++) {
    if ((s_trace[i] ^ p->pc) & 0x1FFFFFFFu) continue;
    printf("%ld: %08X (%08X, %08X, %08X, %08X) de %08X\n", (long)p->frame, p->pc, p->r[4], p->r[5], p->r[6], p->r[7],
           p->r[31]);
    if (s_traced[i]) {
      s_traced[i](p);
      return;
    }
  }
  psx_interp_block(p);
}
static void install_trace(PsxBlockFn *table) {
  for (int i = 0; i < n_trace; i++) {
    PsxBlockFn *at = &table[(s_trace[i] & (PSX_RAM_SIZE - 1)) >> 2];
    if (*at != on_trace) s_traced[i] = *at;
    *at = on_trace;
  }
}

static const char *s_card_path;
static bool s_card_dirty;
static void card_changed(int slot) {
  if (slot == 0) s_card_dirty = true;
}

static void hash_disc(PsxDisc *d) {
  uint8_t sector[PSX_SECTOR], digest[SHA256_DIGEST_SIZE];
  char hex[SHA256_HEX_SIZE];
  Sha256 h;
  sha256_init(&h);
  uint32_t n = 0;
  while (psx_disc_read(d, n, sector)) {
    sha256_update(&h, sector, sizeof(sector));
    n++;
  }
  sha256_final(&h, digest);
  sha256_to_hex(digest, hex);
  printf("%u de %u setores: %s\n", n, psx_disc_sectors(d), hex);
}

int main(int argc, char **argv) {
  const char *disc_path = NULL, *patch = NULL, *patch_cache = NULL, *load = NULL, *coverage = NULL;
  long frames = 600, hash_every = 0, compare_from = 0, compared = 0;
  bool native = false, compare = false, disc_hash = false;
  uint32_t fixes = 0, reforms = 0;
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
    else if (!strcmp(a, "--poke")) ok = parse_at(s_poke, &n_poke, v);
    else if (!strcmp(a, "--monkey")) ok = parse_at(s_monkey, &n_monkey, v);
    else if (!strcmp(a, "--mid-check")) ok = parse_at(s_mid_check, &n_mid_check, v);
    else if (!strcmp(a, "--load")) load = v;
    else if (!strcmp(a, "--card")) s_card_path = v;
    else if (!strcmp(a, "--coverage")) coverage = v;
    else if (!strcmp(a, "--hash")) hash_every = atol(v);
    else if (!strcmp(a, "--native")) native = atoi(v) != 0;
    else if (!strcmp(a, "--compare")) native = compare = atoi(v) != 0;
    else if (!strcmp(a, "--compare-from")) native = compare = true, compare_from = atol(v);
    else if (!strcmp(a, "--patch")) patch = v;
    else if (!strcmp(a, "--patch-cache")) patch_cache = v;
    else if (!strcmp(a, "--disc-hash")) disc_hash = atoi(v) != 0;
    else if (!strcmp(a, "--audit")) s_audit = atoi(v) != 0;
    else if (!strcmp(a, "--wide")) s_wide = atoi(v);
    else if (!strcmp(a, "--wide-objects")) s_wide_objects = atoi(v) != 0;
    else if (!strcmp(a, "--mid")) s_mid = atoi(v) != 0;
    else if (!strcmp(a, "--marks")) s_marks = atoi(v) != 0;
    else if (!strcmp(a, "--objects")) s_objects = v, s_marks = true;
    else if (!strcmp(a, "--watch")) ok = parse_watch(v);
    else if (!strcmp(a, "--trace")) ok = parse_trace(v);
    else if (!strcmp(a, "--difficulty")) xps_diff_set(v);
    else if (!strcmp(a, "--fix")) ok = mmx6_fix_parse(v, &fixes), mmx6_fix_set(fixes);
    else if (!strcmp(a, "--reform")) ok = mmx6_reform_parse(v, &reforms), mmx6_reform_set(reforms);
    else if (!strcmp(a, "--hud")) xps_view_set_hud_edge(strcmp(v, "center") != 0);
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
  char exe_name[64] = "";
  if (disc) {
    PatchStatus st = patch ? psx_disc_patch(disc, patch, patch_cache, NULL, NULL) : PATCH_OK;
    if (st != PATCH_OK) {
      fprintf(stderr, "%s: %s\n", patch, patch_status_text(st));
      return 1;
    }
    if (disc_hash) {
      hash_disc(disc);
      return 0;
    }
    p->host.read_sector = psx_disc_read;
    p->host.user = disc;
    p->host.sectors = psx_disc_sectors(disc);
    if (!psx_boot_disc(p, exe_name, sizeof(exe_name))) {
      fprintf(stderr, "o disco não tem um executável\n");
      return 1;
    }
    printf("%s: pc %08X\n", exe_name, p->pc);
  } else {
    size_t n;
    uint8_t *exe = fs_read_all(disc_path, &n, PSX_RAM_SIZE + 0x800);
    if (!exe || !psx_load_exe(p, exe, n)) {
      fprintf(stderr, "não abri %s\n", disc_path);
      return 1;
    }
    free(exe);
  }
  for (size_t i = 0; i < sizeof(k_games) / sizeof(k_games[0]); i++)
    if (!strcmp(exe_name, k_games[i].exe)) s_game = &k_games[i];
  if (load) {
    size_t n;
    uint8_t *s = fs_read_all(load, &n, PSX_SAVE_BYTES);
    if (!s || (!psx_state_import(p, PSX_STATE_VERSION, s, n) && !psx_state_import(p, 2, s, n))) {
      fprintf(stderr, "estado inválido: %s\n", load);
      return 1;
    }
    free(s);
  }
  if (coverage) p->host.coverage = (uint8_t *)calloc(1, PSX_RAM_SIZE / 4);
  if (s_wav) wav_header();
  const PsxGenCode *code = native && s_game ? s_game->code : NULL;
  if (native && !code) {
    fprintf(stderr, "sem código gerado de %s neste build\n", exe_name);
    return 2;
  }
  if ((native || n_trace) && !psx_gen_attach(p, code)) return 1;
  if (native) {
    s_game->install(psx_gen_table());
    int dropped = psx_gen_drop_hooks(p);
    if (dropped) fprintf(stderr, "%d ganchos em rotinas mudadas ficam desligados\n", dropped);
    if (s_wide_objects) xps_wide_set(s_wide);
  }
  if (n_trace) install_trace(psx_gen_table());
  s_marks = s_marks && s_game && s_game->glow;
  if (s_game && (s_wide || s_mid || s_marks)) xps_view_set(p, s_wide, s_mid, s_marks);
  long tiles = 0, tiles_wrong = 0, off_pixels = 0, off_frames = 0, off_first = 0;
  Psx *ref = NULL;
  uint8_t *before = NULL;
  if (compare) {
    ref = (Psx *)malloc(sizeof(Psx));
    before = (uint8_t *)malloc(PSX_STATE_BYTES);
    if (!ref || !before) return 1;
  }

  while ((long)p->frame < frames) {
    long next = (long)p->frame + 1;
    p->buttons[0] = (uint16_t)(pad_script_held((int)next) | monkey_buttons(next));
    bool check = ref && next > compare_from;
    if (check && !compared) {
      memcpy(ref, p, sizeof(Psx));
      ref->host.native = NULL;
      ref->host.scene = NULL;
      ref->host.tty = NULL;
      ref->host.card_changed = NULL;
      ref->host.code_changed = NULL;
    }
    for (int i = 0; i < n_poke; i++)
      if (hits(&s_poke[i], next) && (!poke(p, s_poke[i].path) || (check && !poke(ref, s_poke[i].path)))) {
        fprintf(stderr, "opção inválida: --poke %s\n", s_poke[i].path);
        return 2;
      }
    if (check) {
      memcpy(before, p, PSX_STATE_BYTES);
      compared++;
      ref->buttons[0] = p->buttons[0];
      psx_run_frame(ref);
    }
    psx_run_frame(p);
    long f = (long)p->frame;
    if (check && (memcmp(p, ref, PSX_STATE_BYTES) != 0 || p->host.audio_frames != ref->host.audio_frames ||
                memcmp(p->host.audio, ref->host.audio, (size_t)p->host.audio_frames * 4) != 0)) {
      printf("quadro %ld: estado diferente\n", f);
      show_diffs(p, ref);
      find_divergence(p, ref, before);
      result = 3;
      break;
    }
    if (s_audit) {
      uint32_t at = 0;
      int stale = psx_gen_stale(p, &at);
      if (stale) {
        printf("quadro %ld: %d rotinas geradas em uso já não batem com a RAM (a primeira em %08X)\n", f, stale, at);
        result = 4;
        break;
      }
    }
    if (s_wide && s_game) {
      xps_view_check(p, &tiles, &tiles_wrong);
      long n = wide_diff(p);
      off_pixels += n;
      if (n && !off_frames++) off_first = f;
    }
    if (n_mid_check) mid_check(p, f);
    if (s_objects) see_objects(p);
    if (n_watch) watch(p, f);
    if (s_wav) {
      fwrite(p->host.audio, 4, (size_t)p->host.audio_frames, s_wav);
      s_wav_frames += (uint32_t)p->host.audio_frames;
    }
    for (int i = 0; i < n_shot; i++)
      if (hits(&s_shot[i], f)) shot(p, s_shot[i].path, f);
    for (int i = 0; i < n_vram; i++)
      if (hits(&s_vram[i], f)) vram_png(p, s_vram[i].path);
    for (int i = 0; i < n_save; i++)
      if (hits(&s_save[i], f)) fs_write_all(s_save[i].path, p, PSX_SAVE_BYTES);
    for (int i = 0; i < n_ram; i++)
      if (hits(&s_ram[i], f)) write_ram(p, s_ram[i].path);
    if (hash_every && f % hash_every == 0) printf("quadro %ld: %016llx\n", f, (unsigned long long)hash(p, PSX_STATE_BYTES));
  }
  printf("fim: quadro %llu, pc %08X, %llu blocos interpretados, %llu nativos\n", (unsigned long long)p->frame, p->pc,
         (unsigned long long)p->host.interp_blocks, (unsigned long long)p->host.native_blocks);
  if (s_wide)
    printf("widescreen: %ld de %ld quadrados do mapa diferentes; meio diferente da tela em %ld quadros (desde %ld), %ld pixels\n",
           tiles_wrong, tiles, off_frames, off_first, off_pixels);
  if (s_objects) write_objects();
  if (n_mid_check)
    printf("quadro do meio: %ld conferidos, %ld pixels estranhos, %ld com mais de 60\n", s_mid_frames, s_mid_strange,
           s_mid_bad);
  if (ref && !result) printf("comparação: 0 divergências em %ld quadros\n", compared);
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

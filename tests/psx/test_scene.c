/* Imagem do meio dos 120 fps no PlayStation (backends/psx/psx_scene.c e
 * psx_gpu.c): figuras sorteadas, cada uma com o seu movimento. As imagens da
 * cena são calculadas juntas; cada uma tem que sair igual à de um desenho comum
 * com as figuras já no lugar, e a imagem dobrada tem que intercalar as que
 * arredondam o meio pixel para baixo e para cima. */
#include <stdlib.h>
#include <string.h>

#include "psx.h"
#include "psx_scene.h"
#include "test_main.h"

#define SCENES 40
#define PRIMS 60
#define MARGIN PSX_MARGIN_MAX /* o que passar da beira cai na linha de baixo e aparece */
#define FULL_W (PSX_SCREEN_W + 2 * MARGIN)
#define PIXELS (FULL_W * PSX_SCREEN_H)

static uint32_t s_seed;
static uint32_t rnd(void) {
  s_seed = s_seed * 1664525u + 1013904223u;
  return s_seed >> 8;
}
static int below(int n) { return (int)(rnd() % (uint32_t)n); }

static Psx *s_p;
static struct { int x, y; } s_move[PRIMS]; /* em meios pixels */
static int s_halves, s_up;
static bool s_mid;

static void hook_begin(Psx *p, int buf, PsxSceneFrame *f) {
  (void)p, (void)buf;
  f->wide = true;
  if (s_mid) f->halves = s_halves;
}
static void hook_prim(Psx *p, int buf, uint32_t addr, PsxPrimMove *m) {
  (void)p, (void)buf;
  const int i = (int)addr - 1;
  m->mark = (uint8_t)(1 + i % 100);
  if (s_mid) {
    m->mid_x = s_move[i].x;
    m->mid_y = s_move[i].y;
  } else if (s_up >= 0) { /* referência: a figura já deslocada */
    m->x = (s_move[i].x + (s_up & PSX_HALF_X ? 1 : 0)) >> 1;
    m->y = (s_move[i].y + (s_up & PSX_HALF_Y ? 1 : 0)) >> 1;
  }
}
static const PsxSceneHooks k_hooks = {hook_begin, NULL, hook_prim};

static uint32_t xy(int x, int y) { return ((uint32_t)x & 0xFFFF) | (uint32_t)y << 16; }
static uint32_t color(void) { return rnd() & 0xFFFFFF; }
static uint32_t semi(void) { return below(3) == 0 ? 0x02000000u : 0; }

/* Triângulo ou quadrilátero, liso, sombreado ou com textura. */
static void poly(int x, int y) {
  const bool quad = below(2), gouraud = below(2), tex = below(2);
  const uint32_t cmd = 0x20000000u | (quad ? 0x08000000u : 0) | (gouraud ? 0x10000000u : 0) | (tex ? 0x04000000u : 0);
  psx_gpu_gp0(s_p, cmd | semi() | color());
  for (int k = 0; k < (quad ? 4 : 3); k++) {
    if (k && gouraud) psx_gpu_gp0(s_p, color());
    psx_gpu_gp0(s_p, xy(x + (k & 1) * (4 + below(60)) + below(9), y + (k >> 1) * (4 + below(60)) + below(9)));
    if (!tex) continue;
    const uint32_t clut = 480u << 6 | 20u, page = (uint32_t)(8 + below(8)) | (uint32_t)below(4) << 5 | (uint32_t)below(3) << 7;
    psx_gpu_gp0(s_p, (rnd() & 0xFFFF) | (k ? page : clut) << 16);
  }
}

static void draw_prims(uint32_t seed) {
  s_seed = seed;
  for (int i = 0; i < PRIMS; i++) {
    const int x = below(PSX_SCREEN_W + 60) - 50, y = below(PSX_SCREEN_H + 40) - 30;
    psx_scene_node(s_p, (uint32_t)i + 1);
    switch (below(5)) {
      case 0: /* cobre a tela de lado a lado: cobre também as margens */
        psx_gpu_gp0(s_p, 0x60000000u | semi() | color());
        psx_gpu_gp0(s_p, xy(0, y));
        psx_gpu_gp0(s_p, xy(PSX_SCREEN_W, 1 + below(40)));
        break;
      case 1:
        psx_gpu_gp0(s_p, 0x7C000000u | semi() | color());
        psx_gpu_gp0(s_p, xy(x, y));
        psx_gpu_gp0(s_p, (rnd() & 0xFFFF) | (480u << 6 | 20u) << 16);
        break;
      case 2:
        psx_gpu_gp0(s_p, 0x50000000u | semi() | color());
        psx_gpu_gp0(s_p, xy(x, y));
        psx_gpu_gp0(s_p, color());
        psx_gpu_gp0(s_p, xy(x + below(80), y + below(80)));
        break;
      default: poly(x, y); break;
    }
  }
  psx_scene_node(s_p, 0);
}

/* Desenha a cena inteira na tela 0 e a mostra. */
static void draw_scene(uint32_t seed) {
  static const uint32_t start[] = {0xE1000008u, 0xE3000000u, 0xE4000000u | 239u << 10 | 319u, 0xE6000000u};
  s_p->cycles += 1000000;
  psx_scene_config(s_p, 0, false, false, NULL); /* imagens novas a cada vez */
  psx_scene_config(s_p, MARGIN, s_mid, true, &k_hooks);
  psx_gpu_gp0(s_p, 0xE5000000u);
  for (size_t i = 0; i < sizeof(start) / sizeof(*start); i++) psx_gpu_gp0(s_p, start[i]);
  psx_gpu_gp0(s_p, 0x02000000u | (seed & 0x3F3F3F)); /* limpa a tela */
  psx_gpu_gp0(s_p, 0);
  psx_gpu_gp0(s_p, xy(PSX_SCREEN_W, PSX_SCREEN_H));
  draw_prims(seed);
}

typedef struct Image {
  uint32_t px[PIXELS];
  uint8_t marks[PIXELS];
} Image;

static void take(int view, Image *out) {
  int w = 0, h = 0;
  psx_scene_image(s_p, view, out->px, &w, &h);
  CHECK(w == FULL_W && h == PSX_SCREEN_H);
  CHECK(psx_scene_marks(s_p, view, out->marks));
}

static bool check_scene(uint32_t seed) {
  static Image want[4], still, full, middle;
  static uint32_t detail[4 * PIXELS];
  static uint8_t marks[4 * PIXELS];
  s_seed = seed ^ 0x55AA;
  const int axes = below(4); /* direções em que as figuras podem parar em meio pixel */
  s_halves = 0;
  for (int i = 0; i < PRIMS; i++) {
    s_move[i].x = below(3) ? below(23) - 11 : 0;
    s_move[i].y = below(3) ? below(23) - 11 : 0;
    if (!(axes & PSX_HALF_X)) s_move[i].x *= 2;
    if (!(axes & PSX_HALF_Y)) s_move[i].y *= 2;
    s_halves |= (s_move[i].x & 1 ? PSX_HALF_X : 0) | (s_move[i].y & 1 ? PSX_HALF_Y : 0);
  }
  s_mid = false;
  for (s_up = -1; s_up < 4; s_up++) {
    draw_scene(seed);
    take(PSX_VIEW_FULL, s_up < 0 ? &still : &want[s_up]);
  }
  s_mid = true;
  draw_scene(seed);
  take(PSX_VIEW_FULL, &full);
  take(PSX_VIEW_MID, &middle);
  if (memcmp(&full, &still, sizeof(full)) || memcmp(&middle, &want[0], sizeof(middle))) return false;
  if (psx_scene_detail(s_p, detail, marks) != (s_halves != 0)) return false;
  if (!s_halves) return true;
  uint32_t lit = 0;
  for (int y = 0; y < 2 * PSX_SCREEN_H; y++)
    for (int x = 0; x < 2 * FULL_W; x++) {
      const int up = ((x & 1 ? 0 : PSX_HALF_X) | (y & 1 ? 0 : PSX_HALF_Y)) & s_halves;
      const size_t to = (size_t)y * 2 * FULL_W + (size_t)x, from = (size_t)(y >> 1) * FULL_W + (size_t)(x >> 1);
      const uint32_t phase = 255 - (detail[to] >> 24);
      if ((detail[to] ^ want[up].px[from]) & 0xFFFFFF || marks[to] != want[up].marks[from]) return false;
      if (phase & ~(uint32_t)s_halves) return false;
      lit += phase != 0;
    }
  return lit > 0;
}

int main(void) {
  s_p = (Psx *)calloc(1, sizeof(Psx));
  if (!s_p) return 1;
  psx_reset(s_p);
  psx_gpu_gp1(s_p, 0x08000001u); /* 320 x 240 */
  psx_gpu_gp1(s_p, 0x03000000u); /* à mostra */
  s_seed = 1;
  for (int y = 0; y < 512; y++) /* texturas e paleta fora das telas, com furos */
    for (int x = 320; x < 1024; x++) s_p->vram[y * PSX_VRAM_W + x] = below(5) ? (uint16_t)rnd() : 0;
  for (uint32_t i = 0; i < SCENES; i++) {
    const bool ok = check_scene(i * 7919u + 1u);
    if (!ok) printf("cena %u, meio pixel em %d\n", i, s_halves);
    CHECK(ok);
    if (!ok) break;
  }
  psx_scene_config(s_p, 0, false, false, NULL);
  free(s_p);
  return TEST_RESULT();
}

/* Quadro do meio dos 120 fps (ppu_interp_*, backends/snes/lakesnes/ppu.c):
 * planos e sprites que andam quantidades sorteadas entre dois quadros. Cada
 * passada tem que sair igual a um quadro comum com tudo no meio do caminho, o
 * que ficou em meio pixel arredondado para o lado da passada; e a tabela de
 * fases tem que dizer o que ficou. */
#include <stdlib.h>
#include <string.h>

#include "../core/test_main.h"
#include "ppu.h"
#include "ppu_wide.h"

#define PAIRS 120
#define LINES 224
#define LAYERS 3 /* os do modo 1 */
#define SPRITES 24
#define ELEMENTS (LAYERS + SPRITES)

static uint32_t s_seed;
static uint32_t rnd(void) {
  s_seed = s_seed * 1664525u + 1013904223u;
  return s_seed >> 8;
}
static int below(int n) { return (int)(rnd() % (uint32_t)n); }

/* Posição na tela: a de um plano é o contrário da rolagem. */
typedef struct Place {
  int x, y;
} Place;

static void put_all(Ppu *ppu, const Place at[ELEMENTS]) {
  for (int i = 0; i < LAYERS; i++) {
    ppu->bgLayer[i].hScroll = (uint16_t)(-at[i].x & 0x3FF);
    ppu->bgLayer[i].vScroll = (uint16_t)(-at[i].y & 0x3FF);
  }
  for (int i = 0; i < SPRITES; i++) {
    const Place *p = &at[LAYERS + i];
    ppu->oam[i * 2] = (uint16_t)((p->x & 0xFF) | (p->y & 0xFF) << 8);
  }
}

typedef struct Image {
  uint8_t pixels[sizeof(((Ppu *)0)->pixelBuffer)];
  uint32_t wide[239 * PPU_WIDE_MAX_WIDTH];
} Image;

static void copy_image(const Ppu *ppu, Image *out) {
  int w, h;
  memset(out, 0, sizeof(*out));
  memcpy(out->pixels, ppu->pixelBuffer, sizeof(out->pixels));
  const uint32_t *wide = ppu_wide_image(&w, &h);
  if (wide) memcpy(out->wide, wide, sizeof(out->wide));
}

static void draw(Ppu *ppu, const Place at[ELEMENTS]) {
  put_all(ppu, at);
  ppu->evenFrame = false; /* a mesma metade do pixelBuffer sempre */
  ppu_handleFrameStart(ppu);
  for (int line = 1; line <= LINES; line++) ppu_runLine(ppu, line);
}

static void random_scene(Ppu *ppu) {
  ppu_reset(ppu);
  for (int i = 0; i < 0x8000; i++) ppu->vram[i] = (i & 0x30) == 0 || below(4) == 0 ? 0 : (uint16_t)rnd();
  for (int i = 0; i < 0x100; i++) ppu->cgram[i] = (uint16_t)rnd() & 0x7FFF;
  for (int i = 0; i < 0x80; i++) ppu->oam[i * 2] = 0xF000; /* fora da tela */
  for (int i = 0; i < 0x80; i++) ppu->oam[i * 2 + 1] = (uint16_t)rnd();
  ppu->forcedBlank = false;
  ppu->mode = 1;
  ppu->brightness = 15;
  for (int i = 0; i < LAYERS; i++) {
    ppu->bgLayer[i].tilemapAdr = (uint16_t)(below(0x20) << 10);
    ppu->bgLayer[i].tileAdr = (uint16_t)(below(8) << 12);
  }
  for (int i = 0; i < 5; i++) {
    ppu->layer[i].mainScreenEnabled = i != 3;
    ppu->layer[i].subScreenEnabled = below(2);
  }
  ppu->addSubscreen = below(2);
  for (int i = 0; i < 6; i++) ppu->mathEnabled[i] = below(2);
}

/* A metade da soma, com o meio pixel para o lado pedido. */
static int middle(int a, int b, bool up) { return (a + b + (up ? 1 : 0)) >> 1; }

static uint32_t s_rows, s_drawn;

static bool check_pair(Ppu *ppu, Image got[4], Image *want) {
  static uint8_t valid[16];
  Place before[ELEMENTS], after[ELEMENTS], mid[ELEMENTS];
  int16_t motion[128][2] = {{0}};
  const int reach = below(4) ? 6 : 1; /* às vezes tudo parado */
  const bool still = below(3) == 0;   /* só os sprites andam */
  int halves = 0;
  memset(valid, 0, sizeof(valid));
  for (int i = 0; i < ELEMENTS; i++) {
    before[i] = i < LAYERS ? (Place){below(1024), below(1024)} : (Place){20 + below(200), 20 + below(160)};
    after[i].x = before[i].x + below(2 * reach - 1) - (reach - 1);
    after[i].y = before[i].y + below(2 * reach - 1) - (reach - 1);
    if (still && i < LAYERS) after[i] = before[i];
    halves |= ((after[i].x - before[i].x) & 1 ? PPU_INTERP_HALF_X : 0) | ((after[i].y - before[i].y) & 1 ? PPU_INTERP_HALF_Y : 0);
    if (i < LAYERS) continue;
    const int s = i - LAYERS;
    motion[s][0] = (int16_t)(after[i].x - before[i].x);
    motion[s][1] = (int16_t)(after[i].y - before[i].y);
    valid[s >> 3] |= (uint8_t)(1 << (s & 7));
  }
  ppu_interp_set_enabled(true);
  draw(ppu, before);
  ppu_interp_set_motion(motion, valid);
  draw(ppu, after);
  if (ppu_interp_begin(0.5f) != halves) return false;
  for (int i = 0; i < ELEMENTS; i++) {
    const int want_phase = ((after[i].x - before[i].x) & 1) | ((after[i].y - before[i].y) & 1) << 1;
    const uint8_t *phase = ppu_interp_phase(below(LINES));
    if (i < LAYERS ? phase[i + 1] != want_phase || phase[(i + 1) | 0x40] != want_phase
                   : phase[0x80 | (i - LAYERS)] != want_phase)
      return false;
  }
  for (int up = 0; up < 4; up++) {
    if ((up & halves) != up) continue;
    const Ppu *pass = ppu_interp_pass(ppu, up);
    if (!pass) return false;
    copy_image(pass, &got[up]);
  }
  ppu_interp_set_enabled(false); /* os quadros de conferência não entram na gravação */
  for (int up = 0; up < 4; up++) {
    if ((up & halves) != up) continue;
    for (int i = 0; i < ELEMENTS; i++) {
      mid[i].x = middle(before[i].x, after[i].x, up & PPU_INTERP_HALF_X);
      mid[i].y = middle(before[i].y, after[i].y, up & PPU_INTERP_HALF_Y);
    }
    draw(ppu, mid);
    copy_image(ppu, want);
    /* a linha que a passada não desenha tem que ser igual à da que ela indica */
    for (int row = 0; row < LINES; row++) {
      const Image *from = &got[up & ppu_interp_row(row)];
      const size_t line = sizeof(want->pixels) / 478, stride = PPU_WIDE_MAX_WIDTH;
      const bool image = memcmp(from->pixels + row * line, want->pixels + row * line, line) == 0;
      const bool wide = memcmp(from->wide + row * stride, want->wide + row * stride, stride * 4) == 0;
      s_rows++;
      s_drawn += (up & ~ppu_interp_row(row)) == 0;
      if (image && wide) continue;
      printf("passada %d, linha %d: imagem %d larga %d\n", up, row, !image, !wide);
      return false;
    }
  }
  return true;
}

int main(void) {
  Ppu *ppu = ppu_init(NULL);
  Image *got = malloc(4 * sizeof(Image)), *want = malloc(sizeof(Image));
  CHECK(ppu && got && want);
  if (!ppu || !got || !want) return TEST_RESULT();
  uint32_t lit = 0;
  for (int i = 0; i < PAIRS; i++) {
    s_seed = (uint32_t)i * 7919u + 1u;
    ppu_wide_set_extra(i & 1 ? 0 : 53);
    random_scene(ppu);
    const bool ok = check_pair(ppu, got, want);
    if (!ok) printf("par %d\n", i);
    CHECK(ok);
    if (!ok) break;
    for (size_t k = 0; k < sizeof(got->pixels); k += 509) lit += got->pixels[k] != 0;
  }
  CHECK(s_drawn < s_rows); /* alguma linha foi poupada */
  CHECK(lit > PAIRS * 100); /* os quadros não estão vazios */
  free(got);
  free(want);
  ppu_free(ppu);
  return TEST_RESULT();
}

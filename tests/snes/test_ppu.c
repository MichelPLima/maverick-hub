/* Desenho por linha do fork da PPU (backends/snes/lakesnes/ppu.c) contra o
 * caminho original, pixel a pixel: estados aleatórios, com os registradores
 * mudando no meio do quadro, em 4:3 e com a tela larga. A imagem e os mapas do
 * brilho e da luz têm que sair iguais. */
#include <stdlib.h>
#include <string.h>

#include "../core/test_main.h"
#include "ppu.h"
#include "ppu_wide.h"

#define FRAMES 200 /* outro número: argumento do programa */
#define LINES 224
#define WIDE_SIZE (239 * PPU_WIDE_MAX_WIDTH)

static uint32_t s_seed;
static uint32_t rnd(void) {
  s_seed = s_seed * 1664525u + 1013904223u;
  return s_seed >> 8;
}
static uint32_t below(uint32_t n) { return rnd() % n; }
static bool chance(uint32_t percent) { return below(100) < percent; }

static void random_layers(Ppu *ppu) {
  for (int i = 0; i < 5; i++) {
    ppu->layer[i].mainScreenEnabled = chance(75);
    ppu->layer[i].subScreenEnabled = chance(50);
    ppu->layer[i].mainScreenWindowed = chance(30);
    ppu->layer[i].subScreenWindowed = chance(30);
  }
}

static void random_windows(Ppu *ppu) {
  static const uint8_t edges[] = {0, 1, 254, 255};
  uint8_t *limits[4] = {&ppu->window1left, &ppu->window1right, &ppu->window2left, &ppu->window2right};
  for (int i = 0; i < 4; i++) *limits[i] = chance(30) ? edges[below(4)] : (uint8_t)rnd();
  for (int i = 0; i < 6; i++) {
    ppu->windowLayer[i].window1enabled = chance(40);
    ppu->windowLayer[i].window2enabled = chance(40);
    ppu->windowLayer[i].window1inversed = chance(50);
    ppu->windowLayer[i].window2inversed = chance(50);
    ppu->windowLayer[i].maskLogic = (uint8_t)below(4);
  }
}

static void random_math(Ppu *ppu) {
  ppu->clipMode = chance(60) ? 0 : (uint8_t)below(4);
  ppu->preventMathMode = chance(60) ? 0 : (uint8_t)below(4);
  ppu->addSubscreen = chance(60);
  ppu->subtractColor = chance(40);
  ppu->halfColor = chance(50);
  for (int i = 0; i < 6; i++) ppu->mathEnabled[i] = chance(40);
  ppu->fixedColorR = (uint8_t)below(32);
  ppu->fixedColorG = (uint8_t)below(32);
  ppu->fixedColorB = (uint8_t)below(32);
}

static void random_background(Ppu *ppu, int i) {
  BgLayer *bg = &ppu->bgLayer[i];
  bg->hScroll = (uint16_t)below(0x400);
  bg->vScroll = (uint16_t)below(0x400);
  bg->tilemapWider = chance(50);
  bg->tilemapHigher = chance(50);
  bg->tilemapAdr = (uint16_t)(below(0x40) << 10);
  bg->tileAdr = (uint16_t)(below(0x10) << 12);
  bg->bigTiles = chance(20);
  bg->mosaicEnabled = chance(20);
}

static void random_mode(Ppu *ppu) {
  /* os modos dos jogos quase sempre; os outros seguem pelo caminho original */
  static const uint8_t common[] = {0, 1, 1, 1, 1, 3};
  ppu->mode = chance(92) ? common[below(6)] : (uint8_t)below(8);
  ppu->bg3priority = chance(50);
  ppu->directColor = chance(5);
  ppu->pseudoHires = chance(3);
}

static void random_state(Ppu *ppu) {
  ppu_reset(ppu);
  bool holes = chance(70); /* tiles vazios e planos de bits zerados */
  for (int i = 0; i < 0x8000; i++)
    ppu->vram[i] = holes && ((rnd() & 3) == 0 || (i & 0x30) == 0) ? 0 : (uint16_t)rnd();
  for (int i = 0; i < 0x100; i++) ppu->cgram[i] = (uint16_t)rnd() & 0x7fff;
  for (int i = 0; i < 0x100; i++) ppu->oam[i] = (uint16_t)rnd();
  for (int i = 0; i < 0x20; i++) ppu->highOam[i] = (uint8_t)rnd();
  ppu->oamAdr = (uint8_t)rnd();
  ppu->objPriority = chance(30);
  ppu->objTileAdr1 = (uint16_t)(below(4) << 13);
  ppu->objTileAdr2 = (uint16_t)(below(8) << 12);
  ppu->objSize = (uint8_t)below(8);
  ppu->objInterlace = chance(5);
  ppu->mosaicSize = (uint8_t)(1 + below(16));
  for (int i = 0; i < 8; i++) ppu->m7matrix[i] = (int16_t)rnd();
  ppu->m7extBg = chance(50);
  ppu->forcedBlank = chance(3);
  ppu->brightness = chance(60) ? 15 : (uint8_t)below(16);
  ppu->evenFrame = chance(50);
  for (int i = 0; i < 4; i++) random_background(ppu, i);
  random_layers(ppu);
  random_mode(ppu);
  if (chance(50)) random_windows(ppu);
  if (chance(70)) random_math(ppu);
}

/* O que os jogos trocam por HDMA ou por IRQ entre uma linha e outra. */
static void change_line(Ppu *ppu) {
  switch (below(12)) {
    case 0: random_background(ppu, (int)below(4)); break;
    case 1: random_layers(ppu); break;
    case 2: random_windows(ppu); break;
    case 3: random_math(ppu); break;
    case 4: random_mode(ppu); break;
    case 5: ppu->brightness = (uint8_t)below(16); break;
    case 6: ppu->forcedBlank = chance(20); break;
    case 7: ppu->cgram[below(0x100)] = (uint16_t)rnd() & 0x7fff; break;
    case 8:
      ppu->mosaicSize = (uint8_t)(1 + below(16));
      ppu->mosaicStartLine = (uint8_t)below(225);
      break;
    default: ppu->bgLayer[below(4)].hScroll = (uint16_t)below(0x400); break;
  }
}

static PpuWideWindow s_window[2][LINES];

static void random_options(void) {
  uint8_t mask[16];
  ppu_wide_set_extra(chance(35) ? 0 : 1 + (int)below(PPU_WIDE_MAX_EXTRA));
  ppu_wide_set_fill_sides(chance(40), chance(40));
  ppu_wide_set_fill_limits(-(int)below(40), 256 + (int)below(40));
  ppu_wide_set_margin_hide(chance(20) ? (uint8_t)below(16) : 0);
  for (int i = 0; i < 4; i++) {
    int cam = (int)below(4096);
    ppu_wide_set_map_edges(i, chance(30), cam, cam - (int)below(80), chance(50) ? -1 : cam + 256 + (int)below(80));
    ppu_wide_set_map_edge_split(i, chance(20) ? (int)below(1024) : -1, cam - (int)below(80), cam + 256 + (int)below(80));
    ppu_wide_set_map_edge_skip(i, (int)below(9), (int)below(9));
    ppu_wide_set_map_edge_period(i, chance(50) ? 0 : 16 + (int)below(64));
    int from = chance(20) ? (int)below(400) : 0;
    ppu_wide_set_margin_range(i, from, from ? from + 1 + (int)below(112) : 0);
  }
  for (int w = 0; w < 2; w++) {
    for (int y = 0; y < LINES; y++) {
      PpuWideWindow *line = &s_window[w][y];
      memset(line, 0, sizeof(*line));
      line->reg_left = (uint8_t)rnd();
      line->reg_right = (uint8_t)rnd();
      line->left = (int16_t)-(int)below(100);
      line->right = (int16_t)(256 + below(100));
    }
    ppu_wide_set_window_lines(w, s_window[w], chance(30) ? LINES : 0);
  }
  for (int i = 0; i < 16; i++) mask[i] = (uint8_t)rnd();
  ppu_wide_set_keep(mask);
  for (int i = 0; i < 16; i++) mask[i] = (uint8_t)rnd();
  ppu_glow_set_sprites(mask);
  ppu_glow_set_enabled(chance(50));
  ppu_layers_set_enabled(chance(50));
  ppu_sprite_limit_set(chance(70));
}

typedef struct Output {
  uint8_t pixels[sizeof(((Ppu *)0)->pixelBuffer)];
  uint32_t wide[WIDE_SIZE], masked[WIDE_SIZE];
  uint8_t glow[WIDE_SIZE], layer[WIDE_SIZE], color[WIDE_SIZE];
  bool range_over, time_over;
} Output;

static void draw(Ppu *ppu, uint32_t seed, bool fast, Output *out) {
  int width = 0, height = 0;
  s_seed = seed;
  random_state(ppu);
  random_options();
  /* na janela das margens valem os registradores da linha */
  for (int y = 0; y < LINES; y += 1 + (int)below(3)) {
    s_window[0][y].reg_left = ppu->window1left;
    s_window[0][y].reg_right = ppu->window1right;
    s_window[1][y].reg_left = ppu->window2left;
    s_window[1][y].reg_right = ppu->window2right;
  }
  uint32_t changes = below(12);
  ppu_fast_set(fast);
  for (int line = 1; line <= LINES; line++) {
    ppu_runLine(ppu, line);
    if (chance(changes)) change_line(ppu);
  }
  ppu_fast_set(true);
  memset(out, 0, sizeof(*out));
  memcpy(out->pixels, ppu->pixelBuffer, sizeof(out->pixels));
  const uint32_t *wide = ppu_wide_image(&width, &height);
  if (wide) memcpy(out->wide, wide, sizeof(out->wide));
  const uint8_t *map = ppu_glow_map(&width, &height);
  if (map) memcpy(out->glow, map, sizeof(out->glow));
  map = ppu_layer_map(&width, &height);
  if (map) memcpy(out->layer, map, sizeof(out->layer));
  map = ppu_color_map(&width, &height);
  if (map) memcpy(out->color, map, sizeof(out->color));
  if (wide) {
    /* a tarja, na largura toda, só poupa os pixels dos sprites marcados */
    memcpy(out->masked, wide, sizeof(out->masked));
    ppu_wide_apply_mask(out->masked, PPU_WIDE_MAX_WIDTH, PPU_WIDE_MAX_WIDTH, 0);
  }
  out->range_over = ppu->rangeOver;
  out->time_over = ppu->timeOver;
}

int main(int argc, char **argv) {
  uint32_t frames = argc > 1 ? (uint32_t)strtoul(argv[1], NULL, 10) : FRAMES;
  Ppu *ppu = ppu_init(NULL);
  Output *slow = malloc(sizeof(Output)), *fast = malloc(sizeof(Output));
  uint32_t lit = 0;
  CHECK(ppu && slow && fast);
  if (!ppu || !slow || !fast) return TEST_RESULT();
  for (uint32_t frame = 0; frame < frames; frame++) {
    draw(ppu, frame * 7919 + 1, false, slow);
    draw(ppu, frame * 7919 + 1, true, fast);
    if (memcmp(slow, fast, sizeof(*slow)) != 0) {
      printf("quadro %u: imagem %d larga %d tarja %d brilho %d camada %d cor %d\n", frame,
             memcmp(slow->pixels, fast->pixels, sizeof(slow->pixels)) != 0, memcmp(slow->wide, fast->wide, sizeof(slow->wide)) != 0,
             memcmp(slow->masked, fast->masked, sizeof(slow->masked)) != 0, memcmp(slow->glow, fast->glow, sizeof(slow->glow)) != 0,
             memcmp(slow->layer, fast->layer, sizeof(slow->layer)) != 0, memcmp(slow->color, fast->color, sizeof(slow->color)) != 0);
      CHECK(!"o desenho por linha saiu diferente do original");
      break;
    }
    for (size_t i = 0; i < sizeof(slow->pixels); i += 509) lit += slow->pixels[i] != 0;
  }
  CHECK(lit > frames * 100); /* os quadros não estão vazios */
  free(slow);
  free(fast);
  ppu_free(ppu);
  return TEST_RESULT();
}

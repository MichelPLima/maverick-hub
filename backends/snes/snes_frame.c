/* Quadro do SNES para o hub: ver snes_frame.h. */
#include "snes_frame.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <snesrecomp/platform.h>

/* LakeSnes (vem com o snesrecomp). */
#include "apu.h"
#include "cpu.h"
#include "dsp.h"
#include "ppu.h"
#include "snes.h"

#include "ppu_wide.h" /* fork do PPU: backends/snes/lakesnes */

#include "util/png.h"

extern Snes *snesrecomp_get_snes(void);

static uint32_t s_image[PPU_WIDE_MAX_WIDTH * 239];
static int s_w = 256;
static int s_h = 224;
static int16_t s_audio[1024 * 2];
static int s_audio_frames;
static uint16_t s_last_offset;
static bool s_offset_valid;
static uint8_t s_platform_buf[512 * 480 * 4];

void snes_frame_set_buttons(uint16_t held) {
  Snes *snes = snesrecomp_get_snes();
  if (!snes) return;
  for (int b = 0; b < 12; b++) snes_setButtonState(snes, 1, b, (held >> b) & 1);
}

static uint32_t s_interp[PPU_WIDE_MAX_WIDTH * 239];
static int s_interp_w, s_interp_h;
/* As passadas da imagem do meio, intercaladas (snes_frame_interp_detail). */
#define DETAIL_PIXELS (4 * PPU_WIDE_MAX_WIDTH * 239)
static int s_halves; /* direções com alguma coisa em meio pixel */
static int s_up;     /* da passada atual: direções arredondadas para cima */
static uint32_t s_detail[DETAIL_PIXELS];
static uint8_t s_detail_layers[DETAIL_PIXELS], s_detail_colors[DETAIL_PIXELS];
static uint8_t s_interp_codes[PPU_WIDE_MAX_WIDTH * 239]; /* de quem é cada pixel, mesmo sem s_layers_on */
/* Brilho: mapa de cada imagem (snes_frame_glow, snes_frame_interp_glow). */
static bool s_glow_on;
static uint8_t s_glow[PPU_WIDE_MAX_WIDTH * 239];
static uint8_t s_interp_glow[PPU_WIDE_MAX_WIDTH * 239];
/* Camadas: mapa de cada imagem (snes_frame_layers, snes_frame_interp_layers). */
static bool s_layers_on;
static uint8_t s_layers[PPU_WIDE_MAX_WIDTH * 239];
static uint8_t s_interp_layers[PPU_WIDE_MAX_WIDTH * 239];
static uint8_t s_colors[PPU_WIDE_MAX_WIDTH * 239]; /* índice da CGRAM */
static uint8_t s_interp_colors[PPU_WIDE_MAX_WIDTH * 239];
static int s_mask_left, s_mask_right; /* tarja das margens (snes_frame_mask_wide) */
static SnesImageOverlay s_overlay;
static void *s_overlay_user;
static int s_brightness; /* brilho mestre no fim do último quadro (0 com forced blank) */

/* Mapas da imagem em que o desenho por cima está rodando (snes_frame_overlay_claim). */
static uint8_t *s_overlay_glow, *s_overlay_layers, *s_overlay_colors, *s_overlay_codes;
static int s_overlay_w, s_overlay_h;

static void run_overlay(uint32_t *image, int w, int h, uint8_t *glow, uint8_t *layers, uint8_t *colors, uint8_t *codes) {
  if (!s_overlay || w <= 256) return;
  s_overlay_glow = s_glow_on ? glow : NULL;
  s_overlay_layers = s_layers_on ? layers : NULL;
  s_overlay_colors = s_layers_on ? colors : NULL;
  s_overlay_codes = codes;
  s_overlay_w = w;
  s_overlay_h = h;
  s_overlay(image, w, h, s_brightness, s_overlay_user);
  s_overlay_glow = s_overlay_layers = s_overlay_colors = s_overlay_codes = NULL;
}

void snes_frame_overlay_claim(int x, int y, int w, int h) {
  if (x < 0) w += x, x = 0;
  if (y < 0) h += y, y = 0;
  if (x + w > s_overlay_w) w = s_overlay_w - x;
  if (y + h > s_overlay_h) h = s_overlay_h - y;
  if (w <= 0 || h <= 0) return;
  for (int r = y; r < y + h; r++) {
    size_t p = (size_t)r * s_overlay_w + x;
    if (s_overlay_glow) memset(s_overlay_glow + p, 0, (size_t)w);
    if (s_overlay_layers) memset(s_overlay_layers + p, SNES_LAYER_NONE, (size_t)w);
    if (s_overlay_colors) memset(s_overlay_colors + p, 0, (size_t)w);
    if (s_overlay_codes) memset(s_overlay_codes + p, SNES_LAYER_NONE, (size_t)w);
  }
}

void snes_frame_set_overlay(SnesImageOverlay fn, void *user) {
  s_overlay = fn;
  s_overlay_user = user;
}

/* Mapa (do brilho ou das camadas) do último quadro desenhado, com stride = w. */
static void extract_map(const uint8_t *map, int gw, int gh, uint8_t *glow, int w, int h) {
  if (!map) return;
  for (int y = 0; y < h; y++) {
    if (y < gh && w <= gw) memcpy(glow + (size_t)y * w, map + (size_t)y * PPU_WIDE_MAX_WIDTH, (size_t)w);
    else memset(glow + (size_t)y * w, 0, (size_t)w);
  }
}

static void extract_glow(uint8_t *glow, int w, int h) {
  int gw, gh;
  const uint8_t *map = ppu_glow_map(&gw, &gh);
  extract_map(map, gw, gh, glow, w, h);
}

static void extract_layers(uint8_t *layers, uint8_t *colors, int w, int h) {
  int gw, gh;
  const uint8_t *map = ppu_layer_map(&gw, &gh);
  extract_map(map, gw, gh, layers, w, h);
  map = ppu_color_map(&gw, &gh);
  extract_map(map, gw, gh, colors, w, h);
}

/* A tarja do widescreen esconde os sprites: o brilho some junto (valor 0);
 * no mapa das camadas, a tarja é SNES_LAYER_NONE. */
static void mask_map(uint8_t *glow, int w, int h, int left, int right, uint8_t value) {
  if (left > w) left = w;
  if (right > w) right = w;
  for (int y = 0; y < h; y++) {
    memset(glow + (size_t)y * w, value, (size_t)left);
    memset(glow + (size_t)y * w + (w - right), value, (size_t)right);
  }
}

static void mask_glow(uint8_t *glow, int w, int h, int left, int right) { mask_map(glow, w, h, left, right, 0); }

/* Imagem da PPU (ou da cópia do quadro intermediário) em RGBA. */
static void extract_ppu(const Ppu *ppu, uint32_t *image, int *out_w, int *out_h) {
  int ww, wh;
  const uint32_t *wide = ppu_wide_image(&ww, &wh);
  if (ww > 256) {
    *out_w = ww;
    *out_h = wh;
    for (int y = 0; y < wh; y++) memcpy(image + (size_t)y * ww, wide + (size_t)y * PPU_WIDE_MAX_WIDTH, (size_t)ww * 4);
    return;
  }
  *out_w = 256;
  int fmt = ppu->pixelOutputFormat;
  int h = ppu->frameOverscan ? 239 : 224;
  *out_h = h;
  int base = ppu->evenFrame ? 0 : 239;
  for (int y = 0; y < h; y++) {
    const uint8_t *src = &ppu->pixelBuffer[(size_t)(base + y) * 2048];
    uint32_t *dst = image + (size_t)y * 256;
    for (int x = 0; x < 256; x++) {
      /* Cada pixel tem dois: subtela (hires) e tela principal; vale a principal. */
      const uint8_t *p = src + x * 8 + 4 + fmt;
      dst[x] = (uint32_t)p[2] | ((uint32_t)p[1] << 8) | ((uint32_t)p[0] << 16) | 0xFF000000u;
    }
  }
}

static void extract_image(Snes *snes) {
  extract_ppu(snes->ppu, s_image, &s_w, &s_h);
  if (s_glow_on) extract_glow(s_glow, s_w, s_h);
  if (s_layers_on) extract_layers(s_layers, s_colors, s_w, s_h);
}

void snes_frame_set_layers(bool on) {
  if (on && !s_layers_on) memset(s_layers, 0, sizeof(s_layers));
  s_layers_on = on;
  ppu_layers_set_enabled(on);
}

void snes_frame_set_sprite_limit(bool on) { ppu_sprite_limit_set(on); }

const uint8_t *snes_frame_layers(void) { return s_layers_on ? s_layers : NULL; }
const uint8_t *snes_frame_interp_layers(void) { return s_layers_on ? s_interp_layers : NULL; }
const uint8_t *snes_frame_colors(void) { return s_layers_on ? s_colors : NULL; }
const uint8_t *snes_frame_interp_colors(void) { return s_layers_on ? s_interp_colors : NULL; }

void snes_frame_set_glow(bool on) {
  if (on && !s_glow_on) memset(s_glow, 0, sizeof(s_glow));
  s_glow_on = on;
  ppu_glow_set_enabled(on);
}

void snes_frame_set_glow_sprites(const uint8_t mask[16]) { ppu_glow_set_sprites(mask); }
const uint8_t *snes_frame_glow(void) { return s_glow_on ? s_glow : NULL; }
const uint8_t *snes_frame_interp_glow(void) { return s_glow_on ? s_interp_glow : NULL; }

void snes_frame_wide_mask(int *left, int *right) {
  *left = s_mask_left;
  *right = s_mask_right;
}

void snes_frame_set_interp(bool on) { ppu_interp_set_enabled(on); }

int snes_frame_interp_begin(float t) {
  static int whole = -1; /* testes: MMX_HALF_OFF deixa o quadro do meio em pixels inteiros */
  if (whole < 0) whole = getenv("MMX_HALF_OFF") != NULL;
  if (!snesrecomp_get_snes()) return 0;
  s_halves = ppu_interp_begin(t);
  if (s_halves < 0) return 0;
  if (whole) s_halves = 0;
  return s_halves == (PPU_INTERP_HALF_X | PPU_INTERP_HALF_Y) ? 4 : s_halves ? 2 : 1;
}

/* A última passada é a que não arredonda nada para cima. */
static int pass_up(int pass) {
  if (s_halves == (PPU_INTERP_HALF_X | PPU_INTERP_HALF_Y)) return 3 - pass;
  return pass ? 0 : s_halves;
}

static int interp_shift(int moved, int axis) { return (-moved + (s_up & axis ? 1 : 0)) >> 1; }
int snes_frame_interp_shift_x(int moved) { return interp_shift(moved, PPU_INTERP_HALF_X); }
int snes_frame_interp_shift_y(int moved) { return interp_shift(moved, PPU_INTERP_HALF_Y); }

const uint32_t *snes_frame_interp_pass(int pass, int *w, int *h) {
  Snes *snes = snesrecomp_get_snes();
  s_up = pass_up(pass);
  Ppu *copy = snes ? ppu_interp_pass(snes->ppu, s_up) : NULL;
  if (!copy) return NULL;
  extract_ppu(copy, s_interp, &s_interp_w, &s_interp_h);
  if (s_glow_on) extract_glow(s_interp_glow, s_interp_w, s_interp_h);
  if (s_layers_on) extract_layers(s_interp_layers, s_interp_colors, s_interp_w, s_interp_h);
  if (s_interp_w > 256 && (s_mask_left || s_mask_right)) {
    ppu_wide_apply_mask(s_interp, s_interp_w, s_mask_left, s_mask_right);
    if (s_glow_on) mask_glow(s_interp_glow, s_interp_w, s_interp_h, s_mask_left, s_mask_right);
    if (s_layers_on) {
      mask_map(s_interp_layers, s_interp_w, s_interp_h, s_mask_left, s_mask_right, SNES_LAYER_NONE);
      mask_map(s_interp_colors, s_interp_w, s_interp_h, s_mask_left, s_mask_right, 0);
    }
  }
  if (s_halves) {
    const int gw = s_interp_w > 256 ? s_interp_w : 256;
    extract_map(ppu_interp_layer_map(), gw, 239, s_interp_codes, s_interp_w, s_interp_h);
    if (s_interp_w > 256) mask_map(s_interp_codes, s_interp_w, s_interp_h, s_mask_left, s_mask_right, SNES_LAYER_NONE);
  }
  run_overlay(s_interp, s_interp_w, s_interp_h, s_interp_glow, s_interp_layers, s_interp_colors,
              s_halves ? s_interp_codes : NULL);
  *w = s_interp_w;
  *h = s_interp_h;
  return s_interp;
}

/* Um elemento em posição P (em meios pixels) ocupa as metades P e P + 1 da
 * imagem dobrada. Com P ímpar, a metade par de cada pixel vem da passada em que
 * ele foi para cima, e a ímpar da outra. Uma linha sem nada em meio pixel numa
 * direção só vem da passada para baixo, que vale para as duas metades. */
void snes_frame_interp_keep(int pass, const uint32_t *image) {
  if (!s_halves) return;
  const int w = s_interp_w, h = s_interp_h, up = pass_up(pass);
  for (int y = 0; y < h; y++) {
    const int halves = ppu_interp_row(y);
    if (up & ~halves) continue;
    const bool split_x = halves & PPU_INTERP_HALF_X, split_y = halves & PPU_INTERP_HALF_Y;
    const int x0 = split_x && !(up & PPU_INTERP_HALF_X), x1 = split_x ? x0 : 1;
    const int sy = split_y && !(up & PPU_INTERP_HALF_Y);
    const size_t from = (size_t)y * w, to = (size_t)(2 * y + sy) * 2 * w;
    const uint8_t *phase = ppu_interp_phase(y), *codes = s_interp_codes + from;
    for (int sx = x0; sx <= x1; sx++) {
      uint32_t *out = s_detail + to + sx;
      for (int x = 0; x < w; x++) out[2 * x] = (image[from + x] | 0xFF000000u) - ((uint32_t)phase[codes[x]] << 24);
      if (!s_layers_on) continue;
      uint8_t *layers = s_detail_layers + to + sx, *colors = s_detail_colors + to + sx;
      for (int x = 0; x < w; x++) {
        layers[2 * x] = s_interp_layers[from + x];
        colors[2 * x] = s_interp_colors[from + x];
      }
    }
    if (split_y || up) continue;
    /* a última passada desta linha: a outra metade é igual */
    memcpy(s_detail + to + 2 * w, s_detail + to, (size_t)w * 2 * sizeof(*s_detail));
    if (!s_layers_on) continue;
    memcpy(s_detail_layers + to + 2 * w, s_detail_layers + to, (size_t)w * 2);
    memcpy(s_detail_colors + to + 2 * w, s_detail_colors + to, (size_t)w * 2);
  }
}

const uint32_t *snes_frame_interp_detail(const uint8_t **layers, const uint8_t **colors) {
  *layers = s_layers_on ? s_detail_layers : NULL;
  *colors = s_layers_on ? s_detail_colors : NULL;
  return s_halves ? s_detail : NULL;
}

static void extract_audio(Snes *snes) {
  Dsp *dsp = snes->apu->dsp;
  uint16_t cur = dsp->sampleOffset;
  if (!s_offset_valid) {
    s_last_offset = cur;
    s_offset_valid = true;
  }
  uint16_t n = (uint16_t)(cur - s_last_offset);
  if (n > 1024) n = 1024; /* estado carregado: o anel do DSP só guarda 1024 */
  uint16_t start = (uint16_t)(cur - n);
  for (int i = 0; i < n; i++) {
    int k = (start + i) & 0x3FF;
    s_audio[i * 2] = dsp->sampleBuffer[k * 2];
    s_audio[i * 2 + 1] = dsp->sampleBuffer[k * 2 + 1];
  }
  s_audio_frames = n;
  s_last_offset = cur;
}

static struct {
  SnesFrameHook before, after;
  void *user;
} s_hooks[SNES_FRAME_HOOK_SLOTS];
static bool s_any_hook;

void snes_frame_set_render_hooks(int slot, SnesFrameHook before_render, SnesFrameHook after_render, void *user) {
  if (slot < 0 || slot >= SNES_FRAME_HOOK_SLOTS) return;
  s_hooks[slot].before = before_render;
  s_hooks[slot].after = after_render;
  s_hooks[slot].user = user;
  s_any_hook = false;
  for (int i = 0; i < SNES_FRAME_HOOK_SLOTS; i++)
    if (s_hooks[i].before || s_hooks[i].after) s_any_hook = true;
}

/* O mesmo que snes_runFrame do LakeSnes, com os ganchos entre o fim do
 * vblank (o NMI do jogo já mandou o OAM e a VRAM) e a primeira linha. */
static void run_frame(Snes *snes) {
  while (snes->inVblank) cpu_runOpcode(snes->cpu);
  for (int i = 0; i < SNES_FRAME_HOOK_SLOTS; i++)
    if (s_hooks[i].before) s_hooks[i].before(s_hooks[i].user);
  uint32_t frame = snes->frames;
  while (!snes->inVblank && frame == snes->frames) cpu_runOpcode(snes->cpu);
  int catchup = (int)snes->apuCatchupCycles;
  int ran = apu_runCycles(snes->apu, catchup);
  snes->apuCatchupCycles -= (double)ran;
  for (int i = 0; i < SNES_FRAME_HOOK_SLOTS; i++)
    if (s_hooks[i].after) s_hooks[i].after(s_hooks[i].user);
}

static SnesColorMath s_math;
static bool s_math_valid;

static void capture_color_math(const Ppu *ppu) {
  SnesColorMath *m = &s_math;
  m->subtract = ppu->subtractColor;
  m->half = ppu->halfColor;
  bool sub_empty = true;
  for (int i = 0; i < 5; i++)
    if (ppu->layer[i].subScreenEnabled) sub_empty = false;
  m->fixed_only = !ppu->addSubscreen || sub_empty;
  m->always = ppu->clipMode == 0 && ppu->preventMathMode == 0;
  m->fixed[0] = ppu->fixedColorR;
  m->fixed[1] = ppu->fixedColorG;
  m->fixed[2] = ppu->fixedColorB;
  for (int i = 0; i < 6; i++) m->layer[i] = ppu->mathEnabled[i];
  m->brightness = ppu->forcedBlank ? 0 : ppu->brightness;
  s_math_valid = true;
}

bool snes_frame_color_math(SnesColorMath *m) {
  if (!s_math_valid || !m) return false;
  *m = s_math;
  return true;
}

const uint16_t *snes_frame_cgram(void) {
  Snes *snes = snesrecomp_get_snes();
  return snes ? snes->ppu->cgram : NULL;
}

const uint8_t *snes_frame_vram(void) {
  Snes *snes = snesrecomp_get_snes();
  return snes ? (const uint8_t *)snes->ppu->vram : NULL;
}

const uint8_t *snes_frame_rom(uint32_t *size) {
  Snes *snes = snesrecomp_get_snes();
  if (size) *size = snes && snes->cart ? (uint32_t)snes->cart->romSize : 0;
  return snes && snes->cart ? snes->cart->rom : NULL;
}

void snes_frame_run(void) {
  Snes *snes = snesrecomp_get_snes();
  if (!snes) return;
  if (s_any_hook) run_frame(snes);
  else snes_runFrame(snes);
  /* O laço para no começo do vblank, antes do NMI: é o brilho das últimas
   * linhas desenhadas. */
  s_brightness = snes->ppu->forcedBlank ? 0 : snes->ppu->brightness;
  capture_color_math(snes->ppu);
  extract_image(snes);
  extract_audio(snes);
}

uint16_t *snes_frame_oam(void) {
  Snes *snes = snesrecomp_get_snes();
  return snes ? snes->ppu->oam : NULL;
}

uint8_t *snes_frame_high_oam(void) {
  Snes *snes = snesrecomp_get_snes();
  return snes ? snes->ppu->highOam : NULL;
}

void snes_frame_mask_wide(int left, int right) {
  s_mask_left = left > 0 ? left : 0;
  s_mask_right = right > 0 ? right : 0;
  if (s_w > 256 && (s_mask_left || s_mask_right)) {
    ppu_wide_apply_mask(s_image, s_w, s_mask_left, s_mask_right);
    if (s_glow_on) mask_glow(s_glow, s_w, s_h, s_mask_left, s_mask_right);
    if (s_layers_on) {
      mask_map(s_layers, s_w, s_h, s_mask_left, s_mask_right, SNES_LAYER_NONE);
      mask_map(s_colors, s_w, s_h, s_mask_left, s_mask_right, 0);
    }
  }
  run_overlay(s_image, s_w, s_h, s_glow, s_layers, s_colors, NULL);
}

uint8_t *snes_frame_wram(void) {
  Snes *snes = snesrecomp_get_snes();
  return snes ? snes->ram : NULL;
}

int snes_frame_brightness(void) { return s_brightness; }

int snes_frame_bg_width(int layer) {
  Snes *snes = snesrecomp_get_snes();
  return snes && layer >= 0 && layer < 4 && snes->ppu->bgLayer[layer].tilemapWider ? 512 : 256;
}

int snes_frame_bg_height(int layer) {
  Snes *snes = snesrecomp_get_snes();
  return snes && layer >= 0 && layer < 4 && snes->ppu->bgLayer[layer].tilemapHigher ? 512 : 256;
}

void snes_frame_set_skip(bool on) { ppu_skip_set(on); }

void snes_frame_set_wide(int extra) { ppu_wide_set_extra(extra); }

const uint32_t *snes_frame_image(int *w, int *h) {
  *w = s_w;
  *h = s_h;
  return s_image;
}

const int16_t *snes_frame_audio(int *frames) {
  *frames = s_audio_frames;
  return s_audio;
}

void snes_frame_present_to_platform(void) {
  Snes *snes = snesrecomp_get_snes();
  if (!snes) return;
  snes_setPixels(snes, s_platform_buf);
  platform_present_frame(s_platform_buf);
}

bool snes_frame_write_png(const char *path) { return png_write_rgba(path, s_image, s_w, s_h); }

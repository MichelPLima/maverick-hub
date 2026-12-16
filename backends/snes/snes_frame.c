/* Quadro do SNES para o hub: ver snes_frame.h. */
#include "snes_frame.h"

#include <stdio.h>
#include <string.h>

#include <snesrecomp/platform.h>

/* LakeSnes (vem com o snesrecomp). */
#include "apu.h"
#include "cpu.h"
#include "dsp.h"
#include "ppu.h"
#include "snes.h"

#include "ppu_wide.h" /* fork do PPU: backends/snes/lakesnes */

#include "stb_image_write.h" /* implementação no stb_impl.c do snesrecomp */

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
static int s_mask_left, s_mask_right; /* tarja das margens (snes_frame_mask_wide) */
static SnesImageOverlay s_overlay;
static void *s_overlay_user;
static int s_brightness; /* brilho mestre no fim do último quadro (0 com forced blank) */

static void run_overlay(uint32_t *image, int w, int h) {
  if (s_overlay && w > 256) s_overlay(image, w, h, s_brightness, s_overlay_user);
}

void snes_frame_set_overlay(SnesImageOverlay fn, void *user) {
  s_overlay = fn;
  s_overlay_user = user;
}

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

static void extract_image(Snes *snes) { extract_ppu(snes->ppu, s_image, &s_w, &s_h); }

void snes_frame_set_interp(bool on) { ppu_interp_set_enabled(on); }

const uint32_t *snes_frame_interp(float t, int *w, int *h) {
  Snes *snes = snesrecomp_get_snes();
  if (!snes) return NULL;
  Ppu *copy = ppu_interp_render(snes->ppu, t);
  if (!copy) return NULL;
  extract_ppu(copy, s_interp, &s_interp_w, &s_interp_h);
  if (s_interp_w > 256 && (s_mask_left || s_mask_right))
    ppu_wide_apply_mask(s_interp, s_interp_w, s_mask_left, s_mask_right);
  run_overlay(s_interp, s_interp_w, s_interp_h);
  *w = s_interp_w;
  *h = s_interp_h;
  return s_interp;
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

static SnesFrameHook s_before_render;
static SnesFrameHook s_after_render;
static void *s_hook_user;

void snes_frame_set_render_hooks(SnesFrameHook before_render, SnesFrameHook after_render, void *user) {
  s_before_render = before_render;
  s_after_render = after_render;
  s_hook_user = user;
}

/* O mesmo que snes_runFrame do LakeSnes, com os ganchos entre o fim do
 * vblank (o NMI do jogo já mandou o OAM e a VRAM) e a primeira linha. */
static void run_frame(Snes *snes) {
  while (snes->inVblank) cpu_runOpcode(snes->cpu);
  if (s_before_render) s_before_render(s_hook_user);
  uint32_t frame = snes->frames;
  while (!snes->inVblank && frame == snes->frames) cpu_runOpcode(snes->cpu);
  int catchup = (int)snes->apuCatchupCycles;
  int ran = apu_runCycles(snes->apu, catchup);
  snes->apuCatchupCycles -= (double)ran;
  if (s_after_render) s_after_render(s_hook_user);
}

void snes_frame_run(void) {
  Snes *snes = snesrecomp_get_snes();
  if (!snes) return;
  if (s_before_render || s_after_render) run_frame(snes);
  else snes_runFrame(snes);
  /* O laço para no começo do vblank, antes do NMI: é o brilho das últimas
   * linhas desenhadas. */
  s_brightness = snes->ppu->forcedBlank ? 0 : snes->ppu->brightness;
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
  if (s_w > 256 && (s_mask_left || s_mask_right)) ppu_wide_apply_mask(s_image, s_w, s_mask_left, s_mask_right);
  run_overlay(s_image, s_w, s_h);
}

uint8_t *snes_frame_wram(void) {
  Snes *snes = snesrecomp_get_snes();
  return snes ? snes->ram : NULL;
}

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

bool snes_frame_write_png(const char *path) { return snes_write_png(path, s_image, s_w, s_h); }

bool snes_write_png(const char *path, const void *rgba, int w, int h) {
  bool ok = stbi_write_png(path, w, h, 4, rgba, w * 4) != 0;
  if (ok) fprintf(stderr, "captura: %s\n", path);
  else fprintf(stderr, "captura: falha ao gravar %s\n", path);
  return ok;
}

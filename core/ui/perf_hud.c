/* Painel de desempenho: ver perf_hud.h. */
#include "perf_hud.h"

#include <SDL.h>
#include <stdio.h>

#include "ui/i18n.h"
#include "ui/theme.h"
#include "video/video.h"

static struct {
  bool on;
  int hz;
  Uint64 t0;
  int frames, images, presents;
  double emu_sum, emu_max;
  /* Último meio segundo. */
  double fps_game, fps_image, fps_present, emu_avg, emu_peak;
} P;

void perf_hud_set_enabled(bool on) {
  P.on = on;
  P.t0 = 0;
}

bool perf_hud_enabled(void) { return P.on; }

void perf_hud_set_display_hz(int hz) { P.hz = hz; }

static void roll(void) {
  Uint64 now = SDL_GetPerformanceCounter(), freq = SDL_GetPerformanceFrequency();
  if (!P.t0) {
    P.t0 = now;
    P.frames = P.images = P.presents = 0;
    P.emu_sum = P.emu_max = 0;
    return;
  }
  double dt = (double)(now - P.t0) / (double)freq;
  if (dt < 0.5) return;
  P.fps_game = P.frames / dt;
  P.fps_image = P.images / dt;
  P.fps_present = P.presents / dt;
  P.emu_avg = P.frames ? P.emu_sum / P.frames : 0;
  P.emu_peak = P.emu_max;
  P.t0 = now;
  P.frames = P.images = P.presents = 0;
  P.emu_sum = P.emu_max = 0;
}

void perf_hud_frame(double emu_ms) {
  if (!P.on) return;
  roll();
  P.frames++;
  P.emu_sum += emu_ms;
  if (emu_ms > P.emu_max) P.emu_max = emu_ms;
}

void perf_hud_present(bool new_image) {
  if (!P.on) return;
  roll();
  P.presents++;
  if (new_image) P.images++;
}

void perf_hud_draw(int fb_w, int fb_h) {
  if (!P.on) return;
  float u = theme_unit(fb_w, fb_h, NULL, NULL);
  float ts = theme_text_scale(u, 0.75f);
  char lines[4][48];
  snprintf(lines[0], sizeof(lines[0]), tr("JOGO   %5.1f Q/S"), P.fps_game);
  snprintf(lines[1], sizeof(lines[1]), tr("IMAGEM %5.1f /S"), P.fps_image);
  snprintf(lines[2], sizeof(lines[2]), tr("EMUL %4.1f MS (%4.1f)"), P.emu_avg, P.emu_peak);
  snprintf(lines[3], sizeof(lines[3]), tr("TELA %3d HZ  %5.1f"), P.hz, P.fps_present);
  float lh = video_font_height(ts), w = 0;
  for (int i = 0; i < 4; i++) {
    float lw = video_text_width_styled(ts, &theme_lcd_text, lines[i]);
    if (lw > w) w = lw;
  }
  float pad = 4 * ts, frame = 3 * u;
  float pw = w + pad * 2 + frame * 2, ph = lh * 4 + pad * 2 + frame * 2;
  float x = (float)fb_w - pw - 4 * u, y = 4 * u;
  theme_lcd(x, y, pw, ph, u);
  for (int i = 0; i < 4; i++)
    video_draw_text_styled(x + frame + pad, y + frame + pad + lh * (float)i + ts, ts, &theme_lcd_text, lines[i]);
}

/* Roda de armas: ver wheel.h. */
#include "ui/wheel.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ui/theme.h"
#include "video/video.h"

#define STICK_OPEN 0.55f
#define STICK_CLOSE 0.35f
#define SNAP_DEGREES 40.0f /* a vaga mais perto da direção, até este ângulo */
#define ICON WHEEL_ICON
#define RADIUS 44.0f

void wheel_reset(Wheel *w) {
  w->open = false;
  w->aim = -1;
  w->show = 0;
}

static int aim_at(const WheelSlot *slots, int n, float x, float y) {
  int best = -1;
  float angle = atan2f(x, -y) * 57.29578f, near_by = SNAP_DEGREES;
  for (int i = 0; i < n; i++) {
    if (!slots[i].used || !slots[i].owned) continue;
    float d = fabsf(fmodf(angle - (float)i * 360.0f / (float)n + 540.0f, 360.0f) - 180.0f);
    if (d < near_by) {
      near_by = d;
      best = i;
    }
  }
  return best;
}

int wheel_update(Wheel *w, const WheelSlot *slots, int n, bool can, float x, float y) {
  int chosen = -1;
  float len = sqrtf(x * x + y * y);
  if (!can) {
    w->open = false;
    w->aim = -1;
  } else if (len >= STICK_OPEN) {
    w->open = true;
    w->aim = aim_at(slots, n, x / len, y / len);
  } else if (w->open && len < STICK_CLOSE) { /* soltou: vale o último lugar apontado */
    w->open = false;
    chosen = w->aim;
  }
  w->show += w->open ? 0.25f : -0.2f;
  if (w->show > 1.0f) w->show = 1.0f;
  if (w->show < 0.0f) w->show = 0.0f;
  return chosen;
}

/* --- ícones ----------------------------------------------------------------------- */

void wheel_frame(uint32_t out[ICON * ICON]) {
  static const uint8_t k_inset[ICON] = {3, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 3};
  const uint32_t line = 0xFF1C0C08u, metal = 0xFFE0D4C8u, shade = 0xFF98847Cu, inside = 0xFF2C1810u;
  for (int y = 0; y < ICON; y++)
    for (int x = 0; x < ICON; x++) {
      int in = k_inset[y];
      uint32_t v = 0;
      if (x >= in && x < ICON - in) {
        bool edge = y == 0 || y == ICON - 1 || x == in || x == ICON - 1 - in;
        bool ring = y == 1 || y == ICON - 2 || x <= 1 || x >= ICON - 2;
        v = edge ? line : ring ? (y >= ICON - 3 || x >= ICON - 2 ? shade : metal) : inside;
      }
      out[y * ICON + x] = v;
    }
}

void wheel_tank_icon(uint32_t out[ICON * ICON], const uint32_t *glyph, int gw, int gh) {
  wheel_frame(out);
  for (int y = 2; y < ICON - 3; y++) /* fundo claro: o contorno do tanque é escuro */
    for (int x = 2; x < ICON - 2; x++) out[y * ICON + x] = 0xFFF0E8E0u;
  for (int y = 0; y < gh; y++)
    for (int x = 0; x < gw; x++)
      if (glyph[y * gw + x]) out[(y + 3) * ICON + x + 2] = glyph[y * gw + x];
}

/* --- desenho ----------------------------------------------------------------------- */

static uint32_t with_alpha(uint32_t rgb, float a) { return (rgb & 0xFFFFFF00u) | (uint32_t)(a * 255.0f + 0.5f); }

static void bar(float x, float y, float s, float fill, float a) {
  video_fill_rect(x, y, 14 * s, 3 * s, with_alpha(0x101018FFu, 0.85f * a));
  float w = floorf(12.0f * fill + 0.5f) * s;
  if (fill > 0 && w < s) w = s;
  if (w > 0) video_fill_rect(x + s, y + s, w, s, with_alpha(0xFFC020FFu, a));
}

/* Disco escuro com um furo no meio, em linhas de um pixel do jogo. */
static void disc(float cx, float cy, float ri, float ro, float s, float a) {
  for (float y = -ro; y < ro; y += s) {
    float ym = y + s * 0.5f, wo = ro * ro - ym * ym, wi = ri * ri - ym * ym;
    if (wo <= 0) continue;
    float o = floorf(sqrtf(wo) / s) * s, in = wi > 0 ? floorf(sqrtf(wi) / s) * s : 0;
    uint32_t c = with_alpha(0x081028FFu, 0.55f * a);
    if (in > 0) {
      video_fill_rect(cx - o, cy + y, o - in, s, c);
      video_fill_rect(cx + in, cy + y, o - in, s, c);
    } else {
      video_fill_rect(cx - o, cy + y, 2 * o, s, c);
    }
  }
}

static void draw_slot(const WheelSlot *v, bool aimed, float x, float y, float s, float a) {
  float z = aimed ? s + (s >= 2 ? 1 : 0) : s, half = ICON * z * 0.5f;
  x = floorf(x - half);
  y = floorf(y - half);
  if (!v->owned) { /* vaga vazia: só o lugar */
    video_fill_rect(x + 6 * z, y + 6 * z, 4 * z, 4 * z, with_alpha(0x90A0C0FFu, 0.35f * a));
    return;
  }
  if (v->current || aimed) {
    uint32_t frame = aimed ? 0xFFD040FFu : 0x60C8FFFFu;
    float f = z * (aimed ? 2 : 1);
    video_fill_rect(x - f, y + 2 * z, ICON * z + 2 * f, (ICON - 4) * z, with_alpha(frame, a));
    video_fill_rect(x + 2 * z, y - f, (ICON - 4) * z, ICON * z + 2 * f, with_alpha(frame, a));
    video_fill_rect(x + z - f, y + z - f, (ICON - 2) * z + 2 * f, (ICON - 2) * z + 2 * f, with_alpha(frame, a));
  }
  uint32_t tint = v->dim ? 0x707070FFu : 0xFFFFFFFFu;
  if (v->image >= 0) video_draw_image(v->image, x, y, ICON * z, ICON * z, with_alpha(tint, a));
  if (v->energy >= 0) bar(x + z, y + (ICON - 1) * z, z, v->energy, a);
}

void wheel_draw(const Wheel *w, const WheelSlot *slots, int n, float px, float py) {
  float gx, gy, gw, gh, sx, sy, a = w->show;
  int iw, ih;
  if (a <= 0.0f) return;
  video_game_rect(&gx, &gy, &gw, &gh, &sx, &sy);
  if (gw <= 0 || !video_game_pixels(&iw, &ih)) return;
  float s = floorf(sy + 0.5f);
  if (s < 1) s = 1;
  /* Em volta do personagem, sem sair da imagem do jogo. */
  float cx = gx + px * sx, cy = gy + py * sy;
  float reach = (RADIUS + ICON * 0.5f + 5) * s, top = reach + 12 * s;
  if (cx < gx + reach) cx = gx + reach;
  if (cx > gx + gw - reach) cx = gx + gw - reach;
  if (cy > gy + gh - reach) cy = gy + gh - reach;
  if (cy < gy + top) cy = gy + top;
  cx = floorf(cx);
  cy = floorf(cy);

  float r = RADIUS * (0.6f + 0.4f * a) * s;
  disc(cx, cy, r - 15 * s, r + 13 * s, s, a);
  for (int pass = 0; pass < 2; pass++) /* a apontada por último, por cima */
    for (int i = 0; i < n; i++) {
      bool aimed = i == w->aim;
      if (!slots[i].used || aimed != (pass == 1)) continue;
      float ang = (float)i / (float)n * 6.2831853f;
      draw_slot(&slots[i], aimed, cx + sinf(ang) * r, cy - cosf(ang) * r, s, a);
    }

  if (w->aim < 0 || a < 0.5f) return;
  const char *name = slots[w->aim].name;
  float ts = floorf(s * 0.75f);
  if (ts < 1) ts = 1;
  float tw = video_text_width_styled(ts, &theme_white, name);
  float ty = cy - reach - 11 * s;
  video_fill_rect(floorf(cx - tw * 0.5f) - 4 * s, ty - 3 * s, tw + 8 * s, 7 * ts + 6 * s, with_alpha(0x081028FFu, 0.75f * a));
  video_draw_text_styled(floorf(cx - tw * 0.5f), ty, ts, &theme_white, name);
}

int wheel_test(long frame, float *x, float *y) {
  int chosen = -1;
  for (const char *s = getenv("MMX_WHEEL_STICK"); s && *s;) {
    long a, b;
    float sx, sy;
    if (sscanf(s, "%ld-%ld:%f:%f", &a, &b, &sx, &sy) == 4 && frame >= a && frame <= b) {
      *x = sx;
      *y = sy;
    }
    s = strchr(s, ',');
    if (s) s++;
  }
  for (const char *s = getenv("MMX_WHEEL_AT"); s && *s;) {
    long f;
    int slot;
    if (sscanf(s, "%ld:%d", &f, &slot) == 2 && f == frame) chosen = slot;
    s = strchr(s, ',');
    if (s) s++;
  }
  return chosen;
}

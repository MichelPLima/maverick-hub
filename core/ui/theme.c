/* Identidade visual do Maverick Hub: ver theme.h. */
#include "theme.h"

#include <SDL.h>
#include <math.h>
#include <string.h>

/* Cores em 0xRRGGBBAA. */
#define BG_TOP 0x0C1A4AFFu
#define BG_BOTTOM 0x020414FFu
#define BG_GRID 0x3A68D018u
#define BG_STREAK 0x6CB8FF38u
#define SCANLINE 0x00000040u
#define OUTLINE 0x03050CFFu

const TextStyle theme_chrome = {{0xF4FCFFFFu, 0x9CD4FFFFu, 0x2468E0FFu, 0x78BCFFFFu}, 0x050A24FFu, 0x00000099u, false,
                                true, true};
const TextStyle theme_chrome_off = {{0x8890A0FFu, 0x5C6474FFu, 0x303644FFu, 0x4C5464FFu}, 0x05070EFFu, 0, false,
                                    true, true};
const TextStyle theme_red = {{0xFFF0E0FFu, 0xFF9C80FFu, 0xC81810FFu, 0xFF6040FFu}, 0x200404FFu, 0x00000099u, false, true,
                             true};
const TextStyle theme_gold = {{0xFFFCC8FFu, 0xFFD448FFu, 0xD87000FFu, 0xFFB028FFu}, 0x1E0C00FFu, 0x00000099u, false,
                              true, true};
const TextStyle theme_white = {{0xF4F8FFFFu, 0xF4F8FFFFu, 0xC8D8F0FFu, 0xC8D8F0FFu}, 0, 0x000000B0u, false, true};
const TextStyle theme_dim = {{0x8494B8FFu, 0x8494B8FFu, 0x6C7CA0FFu, 0x6C7CA0FFu}, 0, 0x00000090u, false, true};
const TextStyle theme_lcd_text = {{0xC8FFC8FFu, 0xA0FFA0FFu, 0x70F070FFu, 0x70F070FFu}, 0, 0x0E3A18FFu, false, true};
const TextStyle theme_lcd_dim = {{0x3C9A48FFu, 0x3C9A48FFu, 0x2E8038FFu, 0x2E8038FFu}, 0, 0, false, true};
const TextStyle theme_ok = {{0xD8FFD8FFu, 0x78F890FFu, 0x30C050FFu, 0x58E070FFu}, 0x021408FFu, 0, false, true};
const TextStyle theme_warn = {{0xFFF4C0FFu, 0xFFC040FFu, 0xE07000FFu, 0xFFA020FFu}, 0x1E0C00FFu, 0, false, true};
const TextStyle theme_error = {{0xFFE0D8FFu, 0xFF8070FFu, 0xD02010FFu, 0xFF5040FFu}, 0x200404FFu, 0, false, true};

uint32_t theme_ticks(void) { return SDL_GetTicks(); }

float theme_unit(int fb_w, int fb_h, float *ox, float *oy) {
  float u = fminf((float)fb_w / THEME_W, (float)fb_h / THEME_H);
  if (u <= 0) u = 1;
  if (ox) *ox = floorf(((float)fb_w - THEME_W * u) * 0.5f);
  if (oy) *oy = floorf(((float)fb_h - THEME_H * u) * 0.5f);
  return u;
}

float theme_text_scale(float u, float k) {
  float s = floorf(u * k + 0.01f);
  return s < 1 ? 1 : s;
}

/* Um pixel da tela, no mínimo, para as linhas finas. */
static float px(float u, float k) {
  float v = roundf(u * k);
  return v < 1 ? 1 : v;
}

void theme_background(float fw, float fh, float u) {
  uint32_t t = theme_ticks();
  video_fill_rect_v(0, 0, fw, fh, BG_TOP, BG_BOTTOM);
  /* Grade descendo devagar. */
  float cell = 16 * u, line = px(u, 0.5f);
  float off = fmodf((float)t * u / 120.0f, cell);
  for (float y = off - cell; y < fh; y += cell) video_fill_rect(0, y, fw, line, BG_GRID);
  for (float x = fmodf(fw * 0.5f, cell) - cell; x < fw; x += cell) video_fill_rect(x, 0, line, fh, BG_GRID);
  /* Riscos de velocidade correndo para a esquerda. */
  for (int i = 0; i < 18; i++) {
    unsigned h = (unsigned)i * 2654435761u;
    float y = (float)(h % 997) / 997.0f * fh;
    float len = (40 + (float)((h >> 10) % 120)) * u;
    float speed = (0.25f + (float)((h >> 20) % 100) / 120.0f) * u;
    float span = fw + len;
    float x = fw - fmodf((float)t * speed + (float)(h % 4093) * u, span);
    video_fill_rect(x, y, len, px(u, 0.5f), BG_STREAK);
  }
  /* Linhas de varredura, como numa TV. */
  float step = px(u, 0.75f) < 2 ? 2 : px(u, 0.75f);
  for (float y = 0; y < fh; y += step) video_fill_rect(0, y, fw, 1, SCANLINE);
}

void theme_shade(float fw, float fh) {
  video_fill_rect_v(0, 0, fw, fh, 0x020818C8u, 0x000004E0u);
  for (float y = 0; y < fh; y += 3) video_fill_rect(0, y, fw, 1, SCANLINE);
}

void theme_bar(float x, float y, float w, float h, float u) {
  float o = px(u, 0.5f);
  video_fill_rect(x, y, w, h, OUTLINE);
  video_fill_rect_v(x, y + o, w, h - 2 * o, 0x6A80B0FFu, 0x1C2648FFu);
  video_fill_rect(x, y + o, w, o, 0xD8E4FF90u);
  video_fill_rect(x, y + h - 2 * o, w, o, 0x00000080u);
}

static void rivet(float cx, float cy, float r) {
  video_fill_rect(cx - r, cy - r, 2 * r, 2 * r, 0x1A2236FFu);
  video_fill_rect(cx - r, cy - r, 2 * r - roundf(r * 0.5f), 2 * r - roundf(r * 0.5f), 0xE8F0FFFFu);
  video_fill_rect(cx - r + roundf(r * 0.5f), cy - r + roundf(r * 0.5f), r, r, 0x8C9CC0FFu);
}

/* Moldura de metal; devolve o retângulo de dentro. */
static void frame(float x, float y, float w, float h, float u, bool lit, bool dim, float *ix, float *iy, float *iw,
                  float *ih) {
  float o = px(u, 0.5f), f = px(u, 2.0f);
  uint32_t top = 0xC0D0F0FFu, bottom = 0x404E74FFu;
  if (lit) {
    top = 0xC8FCFFFFu;
    bottom = 0x2C8CE0FFu;
  } else if (dim) {
    top = 0x6C7488FFu;
    bottom = 0x2A303EFFu;
  }
  video_fill_rect(x, y, w, h, OUTLINE);
  video_fill_rect_v(x + o, y + o, w - 2 * o, h - 2 * o, top, bottom);
  video_fill_rect(x + o, y + o, w - 2 * o, o, 0xFFFFFFA0u);       /* luz em cima */
  video_fill_rect(x + o, y + o, o, h - 2 * o, 0xFFFFFF50u);       /* e à esquerda */
  video_fill_rect(x + o, y + h - 2 * o, w - 2 * o, o, 0x00000090u); /* sombra embaixo */
  video_fill_rect(x + w - 2 * o, y + o, o, h - 2 * o, 0x00000060u); /* e à direita */
  float r = fmaxf(1, roundf(f * 0.3f)), c = o + f * 0.5f;
  if (w > 8 * f && h > 6 * f) {
    rivet(x + c, y + c, r);
    rivet(x + w - c, y + c, r);
    rivet(x + c, y + h - c, r);
    rivet(x + w - c, y + h - c, r);
  }
  /* Filete escuro por dentro da moldura. */
  float in = o + f;
  video_fill_rect(x + in, y + in, w - 2 * in, h - 2 * in, OUTLINE);
  *ix = x + in + o;
  *iy = y + in + o;
  *iw = w - 2 * (in + o);
  *ih = h - 2 * (in + o);
}

void theme_panel(float x, float y, float w, float h, float u, bool lit, bool dim) {
  float ix, iy, iw, ih;
  frame(x, y, w, h, u, lit, dim, &ix, &iy, &iw, &ih);
  if (dim) video_fill_rect_v(ix, iy, iw, ih, 0x121828FFu, 0x0A0E18FFu);
  else if (lit) video_fill_rect_v(ix, iy, iw, ih, 0x1C3C84FFu, 0x0C1838FFu);
  else video_fill_rect_v(ix, iy, iw, ih, 0x162A5CFFu, 0x0A1430FFu);
  video_fill_rect(ix, iy, iw, px(u, 0.5f), lit ? 0x8CE0FF70u : 0x5A8CFF38u);
}

void theme_lcd(float x, float y, float w, float h, float u) {
  float ix, iy, iw, ih;
  frame(x, y, w, h, u, false, false, &ix, &iy, &iw, &ih);
  video_fill_rect_v(ix, iy, iw, ih, 0x0C3016FFu, 0x05180AFFu);
  /* Grade de pixels do visor e reflexo no alto. */
  float cell = px(u, 2.0f);
  for (float gx = ix + cell; gx < ix + iw; gx += cell) video_fill_rect(gx, iy, 1, ih, 0x00000028u);
  for (float gy = iy + cell; gy < iy + ih; gy += cell) video_fill_rect(ix, gy, iw, 1, 0x00000028u);
  video_fill_rect_v(ix, iy, iw, ih * 0.35f, 0xB0FFB018u, 0xB0FFB000u);
}

void theme_brackets(float x, float y, float w, float h, float u) {
  uint32_t t = theme_ticks();
  /* Pisca entre laranja e branco e "respira" para fora e para dentro. */
  uint32_t c = (t / 160) % 2 ? 0xFFFFFFFFu : 0xFFA020FFu;
  float phase = (float)(t % 700) / 700.0f;
  float tri = phase < 0.5f ? phase * 2 : 2 - phase * 2;
  float g = roundf((1.5f + tri * 2.0f) * u);
  float len = roundf(10 * u), th = px(u, 1.5f);
  float l = x - g, r = x + w + g, tp = y - g, b = y + h + g;
  video_fill_rect(l, tp, len, th, c);
  video_fill_rect(l, tp, th, len, c);
  video_fill_rect(r - len, tp, len, th, c);
  video_fill_rect(r - th, tp, th, len, c);
  video_fill_rect(l, b - th, len, th, c);
  video_fill_rect(l, b - len, th, len, c);
  video_fill_rect(r - len, b - th, len, th, c);
  video_fill_rect(r - th, b - len, th, len, c);
}

void theme_arrow_v(float cx, float tip_y, float size, int dir, uint32_t rgba) {
  int rows = (int)size;
  if (rows < 2) rows = 2;
  float step = 1;
  for (int i = 0; i < rows; i++) {
    float half = (float)i + 0.5f;
    float y = dir < 0 ? tip_y + (float)i * step : tip_y - (float)(i + 1) * step;
    video_fill_rect(floorf(cx - half), y, 2 * half, step, rgba);
  }
}

float theme_text_wrap(float x, float y, float scale, const TextStyle *st, const char *text, float max_w,
                      int max_lines) {
  char line[512];
  size_t n = 0;
  int lines = 0;
  float lh = video_font_height(scale);
  const char *p = text;
  while (*p) {
    /* Próxima palavra, com o espaço antes dela. */
    const char *w = p;
    while (*w == ' ') w++;
    const char *e = w;
    while (*e && *e != ' ' && *e != '\n') e++;
    char trial[512];
    size_t tn = n;
    memcpy(trial, line, n);
    if (n && tn < sizeof(trial) - 1) trial[tn++] = ' ';
    size_t wl = (size_t)(e - w);
    if (tn + wl >= sizeof(trial)) wl = sizeof(trial) - 1 - tn;
    memcpy(trial + tn, w, wl);
    tn += wl;
    trial[tn] = 0;
    if (n && video_text_width_styled(scale, st, trial) > max_w) {
      line[n] = 0;
      if (max_lines && lines >= max_lines) return (float)lines * lh;
      video_draw_text_styled(x, y + (float)lines * lh, scale, st, line);
      lines++;
      n = 0;
      memcpy(line, w, wl);
      n = wl;
    } else {
      memcpy(line, trial, tn);
      n = tn;
    }
    p = e;
    if (*p == '\n') {
      line[n] = 0;
      if (!(max_lines && lines >= max_lines)) video_draw_text_styled(x, y + (float)lines * lh, scale, st, line);
      lines++;
      n = 0;
      p++;
    }
  }
  if (n && !(max_lines && lines >= max_lines)) {
    line[n] = 0;
    video_draw_text_styled(x, y + (float)lines * lh, scale, st, line);
    lines++;
  }
  return (float)lines * lh;
}

/* Dica do rodapé: "TECLA: ação" separadas por três espaços; a tecla em
 * dourado, a ação em branco. */
/* Percorre as partes da dica; draw = false só mede. */
static float hint_walk(float x, float y, float ts, const char *hint, bool draw) {
  float x0 = x;
  const char *p = hint;
  while (*p) {
    const char *end = strstr(p, "   ");
    size_t n = end ? (size_t)(end - p) : strlen(p);
    char part[96];
    if (n >= sizeof(part)) n = sizeof(part) - 1;
    memcpy(part, p, n);
    part[n] = 0;
    char *colon = strchr(part, ':');
    const char *rest = part;
    if (colon) {
      char key[96];
      size_t kn = (size_t)(colon - part) + 1;
      memcpy(key, part, kn);
      key[kn] = 0;
      if (draw) video_draw_text_styled(x, y, ts, &theme_gold, key);
      x += video_text_width_styled(ts, &theme_gold, key);
      rest = colon + 1;
    }
    if (draw) video_draw_text_styled(x, y, ts, &theme_white, rest);
    x += video_text_width_styled(ts, &theme_white, rest);
    if (!end) break;
    x += video_text_width_styled(ts, &theme_white, "   ");
    p = end + 3;
  }
  return x - x0;
}

void theme_hint(float x, float y, float ts, const char *hint) { hint_walk(x, y, ts, hint, true); }

float theme_hint_width(float ts, const char *hint) { return hint_walk(0, 0, ts, hint, false); }

/* Tela "Botões": ver remap.h. */
#include "remap.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "input/touch.h"
#include "ui/i18n.h"
#include "ui/menu.h"
#include "ui/theme.h"
#include "video/video.h"

#define WAIT_MS 6000

/* Na ordem da tela, com o que cada um faz nos jogos. */
typedef struct Row {
  int bind;
  const char *button, *use;
} Row;
static const Row k_snes[] = {
    {SNES_UP, "Cima", ""},       {SNES_DOWN, "Baixo", ""},      {SNES_LEFT, "Esquerda", ""},
    {SNES_RIGHT, "Direita", ""}, {SNES_B, "B", "Pulo"},         {SNES_Y, "Y", "Tiro"},
    {SNES_A, "A", "Corrida"},    {SNES_X, "X", ""},             {SNES_L, "L", "Arma anterior"},
    {SNES_R, "R", "Próxima arma"}, {SNES_START, "Start", "Pausa"}, {SNES_SELECT, "Select", ""},
    {INPUT_BIND_REWIND, "Rebobinar", "Segurar"},
};
static const Row k_psx[] = {
    {SNES_UP, "Cima", ""},       {SNES_DOWN, "Baixo", ""},      {SNES_LEFT, "Esquerda", ""},
    {SNES_RIGHT, "Direita", ""}, {SNES_B, "X", "Pulo"},         {SNES_Y, "Quadrado", "Tiro"},
    {SNES_A, "Círculo", "Corrida"}, {SNES_X, "Triângulo", "Buster"}, {SNES_L, "L1", "Arma anterior"},
    {SNES_R, "R1", "Próxima arma"}, {INPUT_BIND_L2, "L2", ""}, {INPUT_BIND_R2, "R2", "Giga Attack"},
    {SNES_START, "Start", "Pausa"}, {SNES_SELECT, "Select", ""}, {INPUT_BIND_REWIND, "Rebobinar", "Segurar"},
};
static const Row *k_rows = k_snes;
static int s_binds = (int)(sizeof(k_snes) / sizeof(k_snes[0]));
#define ROWS (s_binds + 1)

void remap_set_psx(bool psx) {
  k_rows = psx ? k_psx : k_snes;
  s_binds = (int)(psx ? sizeof(k_psx) / sizeof(k_psx[0]) : sizeof(k_snes) / sizeof(k_snes[0]));
}

/* Medidas em pixels da fonte. */
#define LINE 13.0f
#define PAD 12.0f
#define HEAD 38.0f
#define FOOT 24.0f
#define COL_NAME 150.0f
#define COL_KEY 110.0f
#define WIDTH (PAD * 2 + COL_NAME + COL_KEY * 2)
#define HEIGHT (PAD + HEAD + LINE * (float)ROWS + FOOT)

typedef struct Layout {
  float s, x, y;
} Layout;

static Layout layout(int fb_w, int fb_h) {
  Layout L;
  float fit = fminf((float)fb_w / (WIDTH + 8), (float)fb_h / (HEIGHT + 4));
  L.s = fit >= 1.0f ? fminf(floorf(fit), ui_scale(fb_h)) : fit;
  L.x = floorf(((float)fb_w - WIDTH * L.s) * 0.5f);
  L.y = floorf(((float)fb_h - HEIGHT * L.s) * 0.5f);
  return L;
}

void remap_open(Remap *r) {
  memset(r, 0, sizeof(*r));
#ifdef __ANDROID__
  r->pad = true;
#else
  r->pad = hub_input_pad_used();
#endif
}

static void stop(Remap *r) {
  hub_input_capture_stop();
  r->waiting = false;
}

void remap_tick(Remap *r) {
  if (r->waiting && (int32_t)(theme_ticks() - r->until) >= 0) stop(r);
}

static void restore(RemapSet set, void *user) {
  for (int i = 0; i < s_binds; i++)
    for (int pad = 0; pad < 2; pad++) {
      int b = k_rows[i].bind;
      char key[64];
      hub_input_bind_key(b, pad != 0, key, sizeof(key));
      set(key, hub_input_bind_default(b, pad != 0), user);
    }
}

/* O botão da linha passa a usar value; quem o usava fica com o antigo dela. */
static void assign(int bind, bool pad, const char *value, RemapSet set, void *user) {
  char key[64], old[48], now[48];
  snprintf(now, sizeof(now), "%s", value);
  snprintf(old, sizeof(old), "%s", hub_input_bind_value(bind, pad));
  if (strcmp(old, now) == 0) return;
  int other = -1;
  for (int i = 0; i < s_binds; i++) {
    int b = k_rows[i].bind;
    if (b != bind && strcmp(hub_input_bind_value(b, pad), now) == 0) other = b;
  }
  if (other >= 0) {
    hub_input_bind_key(other, pad, key, sizeof(key));
    set(key, old, user);
  }
  hub_input_bind_key(bind, pad, key, sizeof(key));
  set(key, now, user);
}

bool remap_handle(Remap *r, InputAction a, RemapSet set, void *user) {
  if (r->waiting) {
    if (a == INPUT_ACTION_NONE) return false;
    r->waiting = false;
    if (a == INPUT_ACTION_CAPTURED) assign(k_rows[r->row].bind, r->pad, hub_input_captured(), set, user);
    else stop(r); /* cancelado, ou um toque na tela */
    return false;
  }
  switch (a) {
  case INPUT_ACTION_UP: r->row = (r->row + ROWS - 1) % ROWS; break;
  case INPUT_ACTION_DOWN: r->row = (r->row + 1) % ROWS; break;
  case INPUT_ACTION_LEFT:
  case INPUT_ACTION_RIGHT: r->pad = !r->pad; break;
  case INPUT_ACTION_ACCEPT:
    if (r->row == s_binds) {
      restore(set, user);
      break;
    }
    r->waiting = true;
    r->until = theme_ticks() + WAIT_MS;
    hub_input_capture(r->pad);
    break;
  case INPUT_ACTION_BACK:
  case INPUT_ACTION_MENU: return true;
  default: break;
  }
  return false;
}

bool remap_pointer(Remap *r, float px, float py, int fb_w, int fb_h, RemapSet set, void *user) {
  if (r->waiting) return remap_handle(r, INPUT_ACTION_CAPTURE_CANCEL, set, user);
  Layout L = layout(fb_w, fb_h);
  float x = (px - L.x) / L.s, y = (py - L.y) / L.s - PAD - HEAD;
  if (x < PAD || x >= WIDTH - PAD || y < 0 || y >= LINE * (float)ROWS) return false;
  int row = (int)(y / LINE);
  bool pad = row == s_binds || x < PAD + COL_NAME ? r->pad : x >= PAD + COL_NAME + COL_KEY;
  if (row == r->row && pad == r->pad) return remap_handle(r, INPUT_ACTION_ACCEPT, set, user);
  r->row = row;
  r->pad = pad;
  return false;
}

static void draw_center(float x, float w, float y, float s, const TextStyle *st, const char *t) {
  video_draw_text_styled(floorf(x + (w - video_text_width_styled(s, st, t)) * 0.5f), y, s, st, t);
}

void remap_draw(const Remap *r, int fb_w, int fb_h) {
  Layout L = layout(fb_w, fb_h);
  float s = L.s, x = L.x + PAD * s, w = (WIDTH - PAD * 2) * s;
  float key_x = x + COL_NAME * s, pad_x = key_x + COL_KEY * s, col = COL_KEY * s;
  theme_shade((float)fb_w, (float)fb_h);
  theme_panel(L.x, L.y, WIDTH * s, HEIGHT * s, s, false, false);
  video_draw_text_styled(x, L.y + (PAD + 1) * s, s, &theme_chrome, tr("Botões"));
  theme_bar(x, L.y + (PAD + 14) * s, w, 3 * s, s);
  float hy = L.y + (PAD + 23) * s;
  draw_center(key_x, col, hy, s, r->pad ? &theme_dim : &theme_gold, tr("Teclado"));
  draw_center(pad_x, col, hy, s, r->pad ? &theme_gold : &theme_dim, tr("Gamepad"));

  uint32_t t = theme_ticks();
  float top = L.y + (PAD + HEAD) * s;
  for (int i = 0; i < ROWS; i++) {
    float y = top + LINE * s * (float)i, ty = y + 3 * s;
    bool sel = i == r->row;
    if (sel) video_fill_rect_v(x - 4 * s, y, w + 8 * s, (LINE - 1) * s, 0x3A9CF050u, 0x1848B850u);
    if (i == s_binds) {
      video_draw_text_styled(x + 10 * s, ty, s, &theme_white, tr("Restaurar os padrões"));
      if (sel && (t / 250) % 2) video_draw_text_styled(x, ty, s, &theme_gold, ">");
      continue;
    }
    video_draw_text_styled(x + 10 * s, ty, s, &theme_white, tr(k_rows[i].button));
    if (k_rows[i].use[0]) {
      const char *use = tr(k_rows[i].use);
      float uw = video_text_width_styled(s, &theme_dim, use);
      video_draw_text_styled(key_x - uw - 10 * s, ty, s, &theme_dim, use);
    }
    for (int pad = 0; pad < 2; pad++) {
      bool here = sel && r->pad == (pad != 0);
      float cx = pad ? pad_x : key_x;
      if (here) {
        video_fill_rect_v(cx + 4 * s, y, col - 8 * s, (LINE - 1) * s, 0x3A9CF0D0u, 0x1848B8D0u);
        video_fill_rect(cx + 4 * s, y, col - 8 * s, s, 0xC8F0FFA0u);
      }
      char label[48];
      hub_input_bind_label(k_rows[i].bind, pad != 0, label, sizeof(label));
      if (here && r->waiting) snprintf(label, sizeof(label), "%s", (t / 250) % 2 ? "..." : "");
      draw_center(cx, col, ty, s, here ? &theme_lcd_text : &theme_white, label);
    }
  }
  float fy = L.y + (HEIGHT - 14) * s;
  if (r->waiting) {
    char b[128];
    int left = ((int)(r->until - t) + 999) / 1000;
    snprintf(b, sizeof(b), "%s (%d)", tr(r->pad ? "Aperte o botão do controle." : "Aperte a tecla. Esc cancela."),
             left < 0 ? 0 : left);
    video_draw_text_styled(x, fy, s, &theme_warn, b);
    return;
  }
  const char *hint = touch_used()         ? "TOQUE: escolher   DE NOVO: trocar   MENU: voltar"
                     : hub_input_pad_used() ? "DIRECIONAL: escolher   A: trocar   B: voltar"
                                            : "SETAS: escolher   ENTER: trocar   ESC: voltar";
  theme_hint(x, fy, s, tr(hint));
}

/* Tela dos lugares de save state: ver slots.h. */
#include "slots.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "input/touch.h"
#include "ui/i18n.h"
#include "ui/menu.h"
#include "ui/theme.h"
#include "video/video.h"

#define COLS 3
#define ROWS (SLOTS_COUNT / COLS)
/* Medidas em pixels da fonte (escala s). */
#define THUMB_W 104.0f /* cabem 17 letras embaixo */
#define THUMB_H 91.0f  /* 256 x 224 na mesma proporção */
#define CELL_W (THUMB_W + 12.0f)
#define CELL_H (THUMB_H + 32.0f)
#define GAP 8.0f
#define PAD 10.0f
#define HEAD 24.0f
#define FOOT 20.0f

typedef struct Layout {
  float s, x, y, w, h;
} Layout;

static Layout layout(int fb_w, int fb_h) {
  Layout L;
  float w = CELL_W * COLS + GAP * (COLS - 1) + PAD * 2;
  float h = CELL_H * ROWS + GAP * (ROWS - 1) + PAD * 2 + HEAD + FOOT;
  float fit = fminf((float)fb_w / (w + 8), (float)fb_h / (h + 8));
  /* Inteira se couber; numa janela pequena, o que der. */
  L.s = fit >= 1.0f ? fminf(floorf(fit), ui_scale(fb_h)) : fit;
  L.w = w * L.s;
  L.h = h * L.s;
  L.x = floorf(((float)fb_w - L.w) * 0.5f);
  L.y = floorf(((float)fb_h - L.h) * 0.5f);
  return L;
}

static void cell(const Layout *L, int i, float *x, float *y) {
  *x = L->x + (PAD + (float)(i % COLS) * (CELL_W + GAP)) * L->s;
  *y = L->y + (PAD + HEAD + (float)(i / COLS) * (CELL_H + GAP)) * L->s;
}

SlotsEvent slots_handle(Slots *s, InputAction a) {
  int c = s->cursor;
  switch (a) {
  case INPUT_ACTION_LEFT: c = c % COLS ? c - 1 : c + COLS - 1; break;
  case INPUT_ACTION_RIGHT: c = c % COLS < COLS - 1 ? c + 1 : c - COLS + 1; break;
  case INPUT_ACTION_UP:
  case INPUT_ACTION_DOWN: c = (c + (a == INPUT_ACTION_UP ? SLOTS_COUNT - COLS : COLS)) % SLOTS_COUNT; break;
  case INPUT_ACTION_ACCEPT:
    if (!s->saving && !s->slot[s->cursor].used) {
      s->notice = "Este lugar está vazio.";
      return SLOTS_EVENT_NONE;
    }
    /* Trocar um lugar que não é o do F5 pede para confirmar. */
    if (s->saving && s->slot[s->cursor].used && s->cursor != s->current && !s->confirm) {
      s->notice = "Já tem um estado aqui. Confirme de novo para trocar.";
      s->confirm = true;
      return SLOTS_EVENT_NONE;
    }
    return SLOTS_EVENT_PICK;
  case INPUT_ACTION_BACK:
  case INPUT_ACTION_MENU: return SLOTS_EVENT_BACK;
  default: return SLOTS_EVENT_NONE;
  }
  if (c != s->cursor) {
    s->notice = NULL;
    s->confirm = false;
  }
  s->cursor = c;
  return SLOTS_EVENT_NONE;
}

SlotsEvent slots_pointer(Slots *s, float px, float py, int fb_w, int fb_h) {
  Layout L = layout(fb_w, fb_h);
  for (int i = 0; i < SLOTS_COUNT; i++) {
    float x, y;
    cell(&L, i, &x, &y);
    if (px < x || py < y || px >= x + CELL_W * L.s || py >= y + CELL_H * L.s) continue;
    if (i == s->cursor) return slots_handle(s, INPUT_ACTION_ACCEPT);
    s->cursor = i;
    s->notice = NULL;
    s->confirm = false;
  }
  return SLOTS_EVENT_NONE;
}

/* Texto cortado para caber em max_w. */
static void draw_fit(float x, float y, float s, const TextStyle *st, const char *text, float max_w) {
  char b[64];
  snprintf(b, sizeof(b), "%s", text);
  size_t n = strlen(b);
  while (n && video_text_width_styled(s, st, b) > max_w) {
    do n--;
    while (n && ((unsigned char)b[n] & 0xC0) == 0x80); /* não corta no meio de um acento */
    b[n] = 0;
  }
  video_draw_text_styled(x, y, s, st, b);
}

void slots_draw(const Slots *sl, int fb_w, int fb_h) {
  Layout L = layout(fb_w, fb_h);
  float s = L.s;
  theme_shade((float)fb_w, (float)fb_h);
  theme_panel(L.x, L.y, L.w, L.h, s, false, false);
  video_draw_text_styled(L.x + PAD * s, L.y + (PAD + 1) * s, s, &theme_chrome,
                         tr(sl->saving ? "Salvar estado" : "Carregar estado"));
  theme_bar(L.x + PAD * s, L.y + (PAD + 14) * s, L.w - PAD * 2 * s, 3 * s, s);
  for (int i = 0; i < SLOTS_COUNT; i++) {
    const SlotView *v = &sl->slot[i];
    bool sel = i == sl->cursor, off = !v->used && !sl->saving;
    float x, y;
    cell(&L, i, &x, &y);
    theme_panel(x, y, CELL_W * s, CELL_H * s, s, sel, off);
    float tx = x + 6 * s, ty = y + 6 * s;
    if (v->used && v->image >= 0) {
      video_draw_image(v->image, tx, ty, THUMB_W * s, THUMB_H * s, sel ? 0xFFFFFFFFu : 0xB0B8C8FFu);
    } else {
      video_fill_rect_v(tx, ty, THUMB_W * s, THUMB_H * s, 0x060C20FFu, 0x0A1636FFu);
      const char *t = tr(v->used ? "Sem imagem" : "Vazio");
      float w = video_text_width_styled(s, &theme_dim, t);
      video_draw_text_styled(tx + floorf((THUMB_W * s - w) * 0.5f), ty + (THUMB_H * 0.5f - 4) * s, s, &theme_dim, t);
    }
    /* Número no canto da miniatura; com o ponto aceso, é o do F5 e do F8. */
    char num[8];
    snprintf(num, sizeof(num), "%d", i + 1);
    bool cur = i == sl->current;
    video_fill_rect(tx, ty, (cur ? 17.0f : 10.0f) * s, 11 * s, 0x04081CD0u);
    video_draw_text_styled(tx + 2 * s, ty + 2 * s, s, &theme_gold, num);
    if (cur) video_fill_rect(tx + 10 * s, ty + 3 * s, 4 * s, 4 * s, 0x58E070FFu);
    float ly = ty + (THUMB_H + 4) * s;
    draw_fit(tx, ly, s, sel ? &theme_white : &theme_dim, v->place, (THUMB_W + 2) * s);
    draw_fit(tx, ly + 10 * s, s, &theme_dim, v->when, (THUMB_W + 2) * s);
  }
  float x, y;
  cell(&L, sl->cursor, &x, &y);
  theme_brackets(x, y, CELL_W * s, CELL_H * s, s);

  float hy = L.y + L.h - (PAD + 8) * s, hx = L.x + PAD * s;
  if (sl->notice) {
    video_draw_text_styled(hx, hy, s, sl->confirm ? &theme_warn : &theme_error, tr(sl->notice));
    return;
  }
  const char *hint = touch_used()         ? "TOQUE: escolher   DE NOVO: confirmar   MENU: voltar"
                     : hub_input_pad_used() ? "DIRECIONAL: escolher   A: confirmar   B: voltar"
                                            : "SETAS: escolher   ENTER: confirmar   ESC: voltar";
  theme_hint(hx, hy, s, tr(hint));
}

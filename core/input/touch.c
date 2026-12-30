/* Controles de toque: ver touch.h. */
#include "touch.h"

#include <SDL.h>
#include <math.h>
#include <string.h>

#include "video/video.h"

#define MAX_FINGERS 10

typedef enum TouchMode { TOUCH_AUTO, TOUCH_ON, TOUCH_OFF } TouchMode;

typedef struct Finger {
  bool active;
  SDL_FingerID id;
  bool dpad;     /* começou no direcional: segue nele até soltar */
  bool wheel;    /* começou no botão da roda */
  bool rewind;   /* segurando o botão de rebobinar */
  uint16_t mask; /* botões que esse dedo aperta (SNES_*, INPUT_BIND_L2 e R2) */
} Finger;

typedef struct Circle {
  float x, y, r;
} Circle;

typedef struct Rect {
  float x, y, w, h;
} Rect;

/* Posições, recalculadas para o tamanho do framebuffer. */
typedef struct Layout {
  int fb_w, fb_h;
  float unit;
  Circle dpad;
  float dpad_zone; /* raio em que um toque vale como direcional */
  Circle face[4];  /* A B X Y */
  float face_hit;  /* raio de toque dos botões (maior que o desenho) */
  Rect l, r, l2, r2, select, start, menu;
  Circle wheel;  /* roda de armas, acima do X */
  Circle rewind; /* rebobinar, acima do direcional */
} Layout;

static const int k_face_button[4] = {SNES_A, SNES_B, SNES_X, SNES_Y};
static const char *const k_face_label[4] = {"A", "B", "X", "Y"};

static struct {
  TouchMode mode;
  TouchContext context;
  bool visible;
  Finger fingers[MAX_FINGERS];
  float px, py;
  bool wheel_on;
  float wheel_x, wheel_y;
  bool rewind_on;
  uint16_t latched; /* apertados desde a última leitura (toque rápido não se perde) */
  bool psx;
  uint16_t read; /* o que a última leitura devolveu */
  Layout lay;
} T;

static void compute_layout(int fb_w, int fb_h) {
  Layout *L = &T.lay;
  if (L->fb_w == fb_w && L->fb_h == fb_h) return;
  L->fb_w = fb_w;
  L->fb_h = fb_h;
  float w = (float)fb_w, h = (float)fb_h;
  float u = fminf(h / 9.0f, w / 16.0f);
  float m = 0.45f * u;
  L->unit = u;
  L->dpad = (Circle){m + 1.9f * u, h - m - 1.9f * u, 1.45f * u};
  L->dpad_zone = 2.2f * u;
  float fx = w - m - 1.9f * u, fy = h - m - 1.9f * u, off = 0.95f * u, br = 0.55f * u;
  L->face[0] = (Circle){fx + off, fy, br}; /* A, à direita */
  L->face[1] = (Circle){fx, fy + off, br}; /* B, embaixo */
  L->face[2] = (Circle){fx, fy - off, br}; /* X, em cima */
  L->face[3] = (Circle){fx - off, fy, br}; /* Y, à esquerda */
  L->face_hit = 0.75f * u;
  L->l = (Rect){m, m, 2.6f * u, 0.85f * u};
  L->r = (Rect){w - m - 2.6f * u, m, 2.6f * u, 0.85f * u};
  L->l2 = (Rect){m + 2.8f * u, m, 1.5f * u, 0.85f * u};
  L->r2 = (Rect){w - m - 4.3f * u, m, 1.5f * u, 0.85f * u};
  L->wheel = (Circle){w - m - 0.6f * u, fy - 2.35f * u, 0.5f * u};
  L->rewind = (Circle){m + 0.6f * u, fy - 2.6f * u, 0.5f * u};
  L->select = (Rect){w * 0.5f - 1.75f * u, h - m - 0.55f * u, 1.5f * u, 0.55f * u};
  L->start = (Rect){w * 0.5f + 0.25f * u, h - m - 0.55f * u, 1.5f * u, 0.55f * u};
  L->menu = (Rect){w * 0.5f - 0.7f * u, m, 1.4f * u, 0.65f * u};
}

static bool in_rect(const Rect *r, float x, float y, float slack) {
  return x >= r->x - slack && x < r->x + r->w + slack && y >= r->y - slack && y < r->y + r->h + slack;
}

static bool in_wheel(float x, float y) {
  float dx = x - T.lay.wheel.x, dy = y - T.lay.wheel.y, r = T.lay.wheel.r * 1.35f;
  return T.wheel_on && T.context == TOUCH_CONTEXT_GAME && dx * dx + dy * dy < r * r;
}

static bool in_rewind(float x, float y) {
  float dx = x - T.lay.rewind.x, dy = y - T.lay.rewind.y, r = T.lay.rewind.r * 1.35f;
  return T.rewind_on && T.context == TOUCH_CONTEXT_GAME && dx * dx + dy * dy < r * r;
}

void touch_set_wheel(bool on) { T.wheel_on = on; }

void touch_set_rewind(bool on) { T.rewind_on = on; }

bool touch_rewind(void) {
  if (T.context != TOUCH_CONTEXT_GAME) return false;
  for (int i = 0; i < MAX_FINGERS; i++)
    if (T.fingers[i].active && T.fingers[i].rewind) return true;
  return false;
}

void touch_wheel_stick(float *x, float *y) {
  *x = *y = 0;
  for (int i = 0; i < MAX_FINGERS; i++)
    if (T.fingers[i].active && T.fingers[i].wheel && T.context == TOUCH_CONTEXT_GAME) {
      *x = T.wheel_x;
      *y = T.wheel_y;
    }
}

static uint16_t dpad_mask(float x, float y) {
  const Layout *L = &T.lay;
  float dx = x - L->dpad.x, dy = y - L->dpad.y;
  float d = sqrtf(dx * dx + dy * dy);
  if (d < L->dpad.r * 0.22f) return 0; /* centro: nada */
  /* Oito direções: o eixo conta quando passa de ~22,5 graus da outra. */
  uint16_t m = 0;
  if (fabsf(dx) > d * 0.38f) m |= (uint16_t)(1u << (dx < 0 ? SNES_LEFT : SNES_RIGHT));
  if (fabsf(dy) > d * 0.38f) m |= (uint16_t)(1u << (dy < 0 ? SNES_UP : SNES_DOWN));
  return m;
}

static uint16_t button_mask(float x, float y) {
  const Layout *L = &T.lay;
  uint16_t m = 0;
  /* Entre dois botões, o dedo aperta os dois (pular e atirar juntos). */
  for (int i = 0; i < 4; i++) {
    float dx = x - L->face[i].x, dy = y - L->face[i].y;
    if (dx * dx + dy * dy < L->face_hit * L->face_hit) m |= (uint16_t)(1u << k_face_button[i]);
  }
  /* Nos menus, só o direcional e A B X Y: o resto da tela é do menu. */
  if (T.context == TOUCH_CONTEXT_MENU) return m;
  float slack = L->unit * 0.15f;
  if (T.psx) { /* encostados: sem folga, para não apertar os dois */
    if (in_rect(&L->l2, x, y, 0)) return (uint16_t)(m | 1u << INPUT_BIND_L2);
    if (in_rect(&L->r2, x, y, 0)) return (uint16_t)(m | 1u << INPUT_BIND_R2);
  }
  if (in_rect(&L->l, x, y, slack)) m |= 1u << SNES_L;
  if (in_rect(&L->r, x, y, slack)) m |= 1u << SNES_R;
  if (in_rect(&L->select, x, y, slack)) m |= 1u << SNES_SELECT;
  if (in_rect(&L->start, x, y, slack)) m |= 1u << SNES_START;
  return m;
}

static bool in_dpad_zone(float x, float y) {
  float dx = x - T.lay.dpad.x, dy = y - T.lay.dpad.y;
  return dx * dx + dy * dy < T.lay.dpad_zone * T.lay.dpad_zone && x < (float)T.lay.fb_w * 0.5f;
}

void touch_init(const Options *o) {
  const char *v = options_get(o, "input.touch", "auto");
  T.mode = strcmp(v, "on") == 0 ? TOUCH_ON : strcmp(v, "off") == 0 ? TOUCH_OFF : TOUCH_AUTO;
  if (T.mode == TOUCH_ON) T.visible = true;
#ifdef __ANDROID__
  static bool first = true;
  if (first) T.visible = true; /* no Android começa visível; depois, segue o uso */
  first = false;
#endif
  if (T.mode == TOUCH_OFF) memset(T.fingers, 0, sizeof(T.fingers));
}

void touch_set_context(TouchContext c) {
  if (T.context == c) return;
  T.context = c;
  T.latched = 0;
  /* Os dedos que estavam na tela não valem no contexto novo até soltarem. */
  for (int i = 0; i < MAX_FINGERS; i++) {
    T.fingers[i].mask = 0;
    T.fingers[i].rewind = false;
  }
}

/* Com input.touch = off, só o jogo fica sem o toque: o hub e os menus precisam
 * dele até para ligar a opção de novo. */
static bool off_in_game(void) { return T.mode == TOUCH_OFF && T.context == TOUCH_CONTEXT_GAME; }

bool touch_visible(void) { return T.visible && T.context != TOUCH_CONTEXT_HUB && !off_in_game(); }

float touch_menu_bottom(void) { return touch_visible() ? T.lay.menu.y + T.lay.menu.h : 0; }

bool touch_used(void) { return T.visible; }

void touch_pointer(float *x, float *y) {
  *x = T.px;
  *y = T.py;
}

void touch_set_psx(bool psx) { T.psx = psx; }

uint16_t touch_snes_buttons(void) {
  T.read = 0;
  if (T.context != TOUCH_CONTEXT_GAME) return 0;
  T.read = T.latched;
  T.latched = 0;
  for (int i = 0; i < MAX_FINGERS; i++)
    if (T.fingers[i].active) T.read |= T.fingers[i].mask;
  return T.read & ((1u << SNES_BUTTON_COUNT) - 1);
}

bool touch_bind_down(int bind) { return T.read >> bind & 1; }

static uint16_t all_fingers(void) {
  uint16_t m = 0;
  for (int i = 0; i < MAX_FINGERS; i++)
    if (T.fingers[i].active) m |= T.fingers[i].mask;
  return m;
}

/* Nos menus: o botão recém-apertado vira ação de navegação. */
static InputAction menu_action(uint16_t pressed) {
  if (pressed & (1u << SNES_UP)) return INPUT_ACTION_UP;
  if (pressed & (1u << SNES_DOWN)) return INPUT_ACTION_DOWN;
  if (pressed & (1u << SNES_LEFT)) return INPUT_ACTION_LEFT;
  if (pressed & (1u << SNES_RIGHT)) return INPUT_ACTION_RIGHT;
  if (pressed & ((1u << SNES_A) | (1u << SNES_B) | (1u << SNES_START))) return INPUT_ACTION_ACCEPT;
  if (pressed & (1u << SNES_Y)) return INPUT_ACTION_BACK;
  return INPUT_ACTION_NONE;
}

static Finger *find_finger(SDL_FingerID id, bool create) {
  for (int i = 0; i < MAX_FINGERS; i++)
    if (T.fingers[i].active && T.fingers[i].id == id) return &T.fingers[i];
  if (!create) return NULL;
  for (int i = 0; i < MAX_FINGERS; i++)
    if (!T.fingers[i].active) {
      memset(&T.fingers[i], 0, sizeof(Finger));
      T.fingers[i].active = true;
      T.fingers[i].id = id;
      return &T.fingers[i];
    }
  return NULL;
}

bool touch_handle_event(const void *sdl_event, int fb_w, int fb_h, InputAction *action) {
  const SDL_Event *e = (const SDL_Event *)sdl_event;
  *action = INPUT_ACTION_NONE;
  switch (e->type) {
  case SDL_KEYDOWN:
    /* Teclado de verdade esconde o controle (o "voltar" do Android não). */
    if (T.mode != TOUCH_ON && e->key.keysym.scancode != SDL_SCANCODE_AC_BACK) T.visible = false;
    return false;
  case SDL_CONTROLLERBUTTONDOWN:
    if (T.mode != TOUCH_ON) T.visible = false;
    return false;
  case SDL_MOUSEBUTTONDOWN:
  case SDL_MOUSEBUTTONUP:
  case SDL_MOUSEMOTION:
    /* Os toques também chegam como mouse; esses ficam com o toque. */
    return (e->type == SDL_MOUSEMOTION ? e->motion.which : e->button.which) == SDL_TOUCH_MOUSEID;
  case SDL_FINGERDOWN:
  case SDL_FINGERMOTION:
  case SDL_FINGERUP:
    break;
  default:
    return false;
  }
  if (off_in_game() && e->type != SDL_FINGERUP) return true;
  compute_layout(fb_w, fb_h);
  float x = e->tfinger.x * (float)fb_w, y = e->tfinger.y * (float)fb_h;

  if (T.context == TOUCH_CONTEXT_HUB) {
    if (e->type == SDL_FINGERDOWN) {
      T.px = x;
      T.py = y;
      *action = INPUT_ACTION_POINTER;
    }
    T.visible = true;
    return true;
  }

  if (e->type == SDL_FINGERDOWN && !T.visible) {
    /* Primeiro toque com o controle escondido: só o mostra. */
    T.visible = true;
    return true;
  }
  uint16_t before = all_fingers();
  Finger *f = find_finger(e->tfinger.fingerId, e->type == SDL_FINGERDOWN);
  if (!f) return true;
  if (e->type == SDL_FINGERUP) {
    f->active = false;
    return true;
  }
  if (e->type == SDL_FINGERDOWN) {
    if (in_rect(&T.lay.menu, x, y, T.lay.unit * 0.15f)) {
      f->active = false;
      *action = INPUT_ACTION_MENU;
      return true;
    }
    f->rewind = in_rewind(x, y);
    f->dpad = !f->rewind && in_dpad_zone(x, y);
    f->wheel = !f->dpad && in_wheel(x, y);
    if (T.context == TOUCH_CONTEXT_MENU && !f->dpad && !button_mask(x, y)) {
      /* Fora do controle: toque no menu. */
      f->active = false;
      T.px = x;
      T.py = y;
      *action = INPUT_ACTION_POINTER;
      return true;
    }
  }
  if (f->rewind) return true; /* vale até soltar, mesmo saindo de cima */
  if (f->wheel) { /* um botão e meio de distância já é o analógico no fim do curso */
    float reach = T.lay.wheel.r * 1.6f, dx = (x - T.lay.wheel.x) / reach, dy = (y - T.lay.wheel.y) / reach;
    float d = sqrtf(dx * dx + dy * dy);
    T.wheel_x = d > 1 ? dx / d : dx;
    T.wheel_y = d > 1 ? dy / d : dy;
    f->mask = 0;
    return true;
  }
  f->mask = f->dpad ? dpad_mask(x, y) : button_mask(x, y);
  T.latched |= f->mask;
  if (T.context == TOUCH_CONTEXT_MENU) *action = menu_action((uint16_t)(all_fingers() & ~before));
  return true;
}

/* Disco feito de faixas horizontais (as camadas só têm retângulos). */
static void fill_circle(float cx, float cy, float r, uint32_t rgba) {
  const int bands = 14;
  float bh = 2.0f * r / (float)bands;
  for (int i = 0; i < bands; i++) {
    float yc = -r + ((float)i + 0.5f) * bh;
    float hw = sqrtf(fmaxf(r * r - yc * yc, 0.0f));
    video_fill_rect(cx - hw, cy + yc - bh * 0.5f, hw * 2.0f, bh, rgba);
  }
}

static void draw_label(float cx, float cy, float scale, uint32_t rgba, const char *text) {
  float tw = video_text_width(scale, text);
  video_draw_text(cx - tw * 0.5f, cy - video_font_height(scale) * 0.5f, scale, rgba, text);
}

/* Os símbolos do PlayStation, também em faixas (i como em k_face_label), sem
 * sobrepor pedaços: a cor é translúcida. */
static void draw_symbol(int i, float cx, float cy, float r) {
  static const uint32_t k_color[4] = {0xFF8080C8u, 0x90B8FFC8u, 0x70E8B0C8u, 0xF0A0E0C8u};
  enum { CIRCLE, CROSS, TRIANGLE, SQUARE };
  const int bands = 20;
  float bh = 2.0f * r / (float)bands, thick = r * 0.28f;
  for (int k = 0; k < bands; k++) {
    float y = -r + ((float)k + 0.5f) * bh, out = 0, in = 0; /* de in a out, dos dois lados */
    if (i == CIRCLE) {
      out = sqrtf(fmaxf(r * r - y * y, 0.0f));
      in = sqrtf(fmaxf((r - thick) * (r - thick) - y * y, 0.0f));
    } else if (i == CROSS) {
      out = fminf(fabsf(y) * 0.9f + thick * 0.7f, r);
      in = fmaxf(fabsf(y) * 0.9f - thick * 0.7f, 0.0f);
    } else if (i == TRIANGLE) {
      if (y > r * 0.8f) continue;
      out = (y + r) * 0.58f;
      in = y > r * 0.8f - thick ? 0.0f : fmaxf(out - thick * 1.15f, 0.0f);
    } else {
      if (fabsf(y) > r * 0.88f) continue;
      out = r * 0.88f;
      in = fabsf(y) > r * 0.88f - thick ? 0.0f : out - thick;
    }
    if (in <= 0.0f) {
      video_fill_rect(cx - out, cy + y - bh * 0.5f, out * 2.0f, bh, k_color[i]);
    } else {
      video_fill_rect(cx - out, cy + y - bh * 0.5f, out - in, bh, k_color[i]);
      video_fill_rect(cx + in, cy + y - bh * 0.5f, out - in, bh, k_color[i]);
    }
  }
}

static void draw_button_rect(const Rect *r, bool pressed, float scale, const char *label) {
  video_fill_rect(r->x, r->y, r->w, r->h, pressed ? 0x37C8FF70u : 0xFFFFFF28u);
  draw_label(r->x + r->w * 0.5f, r->y + r->h * 0.5f, scale, 0xFFFFFFB0u, label);
}

void touch_draw(int fb_w, int fb_h) {
  if (!touch_visible()) return;
  compute_layout(fb_w, fb_h);
  const Layout *L = &T.lay;
  uint16_t held = all_fingers();
  float scale = floorf(L->unit / 30.0f);
  if (scale < 1.0f) scale = 1.0f;
  const uint32_t base = 0xFFFFFF22u, on = 0x37C8FF70u, text = 0xFFFFFFB0u;

  /* Direcional: um disco com a cruz e a direção apertada acesa. */
  fill_circle(L->dpad.x, L->dpad.y, L->dpad.r, base);
  float arm = L->dpad.r * 0.36f;
  video_fill_rect(L->dpad.x - arm * 0.5f, L->dpad.y - L->dpad.r * 0.85f, arm, L->dpad.r * 1.7f, base);
  video_fill_rect(L->dpad.x - L->dpad.r * 0.85f, L->dpad.y - arm * 0.5f, L->dpad.r * 1.7f, arm, base);
  float tip = L->dpad.r * 0.6f, ts = L->dpad.r * 0.3f;
  if (held & (1u << SNES_UP)) fill_circle(L->dpad.x, L->dpad.y - tip, ts, on);
  if (held & (1u << SNES_DOWN)) fill_circle(L->dpad.x, L->dpad.y + tip, ts, on);
  if (held & (1u << SNES_LEFT)) fill_circle(L->dpad.x - tip, L->dpad.y, ts, on);
  if (held & (1u << SNES_RIGHT)) fill_circle(L->dpad.x + tip, L->dpad.y, ts, on);

  for (int i = 0; i < 4; i++) {
    bool p = (held & (1u << k_face_button[i])) != 0;
    fill_circle(L->face[i].x, L->face[i].y, L->face[i].r, p ? on : base);
    if (T.psx) draw_symbol(i, L->face[i].x, L->face[i].y, L->face[i].r * 0.48f);
    else draw_label(L->face[i].x, L->face[i].y, scale * 2.0f, text, k_face_label[i]);
  }
  draw_button_rect(&L->menu, false, scale, "MENU");
  if (T.context == TOUCH_CONTEXT_MENU) return;
  if (T.wheel_on) { /* um anel com oito pontos, como a roda */
    float wx, wy;
    touch_wheel_stick(&wx, &wy);
    fill_circle(L->wheel.x, L->wheel.y, L->wheel.r, wx != 0 || wy != 0 ? on : base);
    for (int i = 0; i < 8; i++) {
      float a = (float)i * 0.78539816f, d = L->wheel.r * 0.13f;
      video_fill_rect(L->wheel.x + sinf(a) * L->wheel.r * 0.62f - d, L->wheel.y - cosf(a) * L->wheel.r * 0.62f - d, 2 * d,
                      2 * d, text);
    }
  }
  if (T.rewind_on) { /* duas setas para trás */
    float r = L->rewind.r;
    fill_circle(L->rewind.x, L->rewind.y, r, touch_rewind() ? on : base);
    for (int i = 0; i < 2; i++)
      for (int k = 0; k < 6; k++) {
        float hh = r * 0.42f * ((float)k + 0.5f) / 6.0f, cw = r * 0.5f / 6.0f;
        video_fill_rect(L->rewind.x + ((float)i - 1.1f) * r * 0.5f + (float)k * cw, L->rewind.y - hh, cw, 2 * hh, text);
      }
  }
  draw_button_rect(&L->l, (held & (1u << SNES_L)) != 0, scale * 1.5f, T.psx ? "L1" : "L");
  draw_button_rect(&L->r, (held & (1u << SNES_R)) != 0, scale * 1.5f, T.psx ? "R1" : "R");
  if (T.psx) {
    draw_button_rect(&L->l2, (held & (1u << INPUT_BIND_L2)) != 0, scale * 1.5f, "L2");
    draw_button_rect(&L->r2, (held & (1u << INPUT_BIND_R2)) != 0, scale * 1.5f, "R2");
  }
  draw_button_rect(&L->select, (held & (1u << SNES_SELECT)) != 0, scale, "SELECT");
  draw_button_rect(&L->start, (held & (1u << SNES_START)) != 0, scale, "START");
}

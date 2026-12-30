/* Imagens à parte da tela do jogo: ver psx_scene.h. */
#include "psx_scene.h"

#include <stdlib.h>

#define IMAGE_W (PSX_SCREEN_W + 2 * PSX_MARGIN_MAX)

typedef struct Buffer {
  uint16_t px[PSX_VIEWS][IMAGE_W * PSX_SCREEN_H];
  uint8_t marks[PSX_VIEWS][IMAGE_W * PSX_SCREEN_H];
  uint8_t halves[PSX_VIEWS][IMAGE_W * PSX_SCREEN_H]; /* só nas do meio, com frame.halves */
  PsxSceneFrame frame;
  bool valid; /* acompanhou a VRAM desde o último psx_scene_begin */
  uint32_t serial;
  int bar_l, bar_r;
} Buffer;

#define SAME_FRAME 100000u /* ciclos; um quadro tem 564 mil */

struct PsxScene {
  int margin;
  bool mid, marks;
  PsxSceneHooks hooks;
  int cur;       /* tela sendo desenhada, -1: outro lugar da VRAM */
  uint32_t node; /* elo da lista, 0: comando fora de lista */
  uint8_t half;  /* psx_scene_set_half */
  int begun;     /* a última tela que começou a ser desenhada, e quando */
  uint64_t begun_at;
  uint32_t serial;
  Buffer buf[2];
};

static int32_t buf_y(int b) { return b * PSX_SCREEN_H; }

/* Primeira coluna da tela original dentro da imagem. */
static uint16_t *view_px(struct PsxScene *s, int b, int view, int32_t x, int32_t y) {
  return &s->buf[b].px[view][y * IMAGE_W + PSX_MARGIN_MAX + x];
}
static void clear_marks(struct PsxScene *s, int b, int view, int32_t x, int32_t y, int32_t n) {
  const size_t at = (size_t)(y * IMAGE_W + PSX_MARGIN_MAX + x);
  if (s->marks) memset(&s->buf[b].marks[view][at], 0, (size_t)n);
  if (view != PSX_VIEW_FULL && s->buf[b].frame.halves) memset(&s->buf[b].halves[view][at], 0, (size_t)n);
}

/* A view existe no quadro da tela b? As de meio pixel, só quando ele precisa. */
static bool has_view(const struct PsxScene *s, int b, int view) {
  if (view <= PSX_VIEW_MID) return true;
  const int up = view - PSX_VIEW_MID;
  return (up & s->buf[b].frame.halves) == up;
}

/* Traz da VRAM um pedaço da tela b, em coordenadas da tela. */
static void sync(Psx *p, int b, int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
  struct PsxScene *s = p->host.scene;
  for (int v = 0; v < PSX_VIEWS; v++)
    for (int32_t y = y0; y < y1 && has_view(s, b, v); y++) {
      memcpy(view_px(s, b, v, x0, y), &p->vram[(buf_y(b) + y) * PSX_VRAM_W + x0], (size_t)(x1 - x0) * 2);
      clear_marks(s, b, v, x0, y, x1 - x0);
    }
}

void psx_scene_config(Psx *p, int margin, bool mid, bool marks, const PsxSceneHooks *hooks) {
  struct PsxScene *s = p->host.scene;
  if (margin < 0) margin = 0;
  if (margin > PSX_MARGIN_MAX) margin = PSX_MARGIN_MAX;
  if (!margin && !mid && !marks) {
    free(s);
    p->host.scene = NULL;
    return;
  }
  if (!s) s = (struct PsxScene *)calloc(1, sizeof(*s));
  p->host.scene = s;
  if (!s) return;
  if (s->margin != margin || s->mid != mid || s->marks != marks) psx_scene_reset(p);
  s->margin = margin;
  s->mid = mid;
  s->marks = marks;
  if (hooks) s->hooks = *hooks;
}

void psx_scene_reset(Psx *p) {
  struct PsxScene *s = p->host.scene;
  if (!s) return;
  s->cur = -1;
  s->node = 0;
  s->begun = -1;
  for (int b = 0; b < 2; b++) s->buf[b].valid = false;
}

/* O jogo escolheu onde desenhar (GP0 E5): começou um quadro. */
void psx_scene_begin(Psx *p) {
  struct PsxScene *s = p->host.scene;
  const PsxGpu *g = &p->gpu;
  s->cur = -1;
  if (g->off_x != 0 || (g->off_y != 0 && g->off_y != PSX_SCREEN_H)) return;
  int b = s->cur = g->off_y ? 1 : 0;
  Buffer *f = &s->buf[b];
  /* O X5 escolhe a mesma tela mais de uma vez por quadro, uma para cada lista
   * de desenho: é o mesmo quadro. */
  bool same = f->valid && b == s->begun && p->cycles - s->begun_at < SAME_FRAME;
  s->begun = b;
  s->begun_at = p->cycles;
  if (same) return;
  PsxSceneFrame now = {0};
  if (s->hooks.begin) s->hooks.begin(p, b, &now);
  if (!f->valid || now.wide != f->frame.wide) {
    memset(f->px, 0, sizeof(f->px));
    memset(f->marks, 0, sizeof(f->marks));
    sync(p, b, 0, 0, PSX_SCREEN_W, PSX_SCREEN_H);
  }
  if (!s->mid) now.halves = 0;
  const int had = f->frame.halves;
  f->frame = now;
  /* As views de meio pixel que este quadro passa a ter partem do que já estava
   * na tela. */
  for (int v = PSX_VIEW_MID + 1; v < PSX_VIEWS; v++) {
    const int up = v - PSX_VIEW_MID;
    if (!has_view(s, b, v) || (f->valid && (up & had) == up)) continue;
    memcpy(f->px[v], f->px[PSX_VIEW_MID], sizeof(f->px[v]));
    memcpy(f->marks[v], f->marks[PSX_VIEW_MID], sizeof(f->marks[v]));
  }
  if (now.halves) memset(f->halves, 0, sizeof(f->halves));
  f->valid = true;
  f->serial = ++s->serial;
  f->bar_l = f->bar_r = 0;
}

void psx_scene_node(Psx *p, uint32_t addr) {
  struct PsxScene *s = p->host.scene;
  s->node = addr;
  if (addr && s->cur >= 0 && s->hooks.node) s->hooks.node(p, s->cur, addr);
}

static bool target(Psx *p, int view, PsxTarget *t) {
  struct PsxScene *s = p->host.scene;
  const PsxGpu *g = &p->gpu;
  int b = s->cur;
  if (b < 0) return false;
  bool wide = s->buf[b].frame.wide;
  if (view == PSX_VIEW_FULL ? !wide && !s->marks : !s->mid || !has_view(s, b, view)) return false;
  int32_t e = wide ? s->margin : 0, top = buf_y(b);
  memset(t, 0, sizeof(*t));
  t->px = s->buf[b].px[view];
  t->marks = s->marks ? s->buf[b].marks[view] : NULL;
  t->halves = view != PSX_VIEW_FULL && s->buf[b].frame.halves ? s->buf[b].halves[view] : NULL;
  t->pitch = IMAGE_W;
  t->org = PSX_MARGIN_MAX - top * IMAGE_W;
  t->x0 = g->clip_x0 <= 0 ? -e : g->clip_x0;
  t->x1 = g->clip_x1 >= PSX_SCREEN_W - 1 ? PSX_SCREEN_W - 1 + e : g->clip_x1;
  t->y0 = g->clip_y0 < top ? top : g->clip_y0;
  t->y1 = g->clip_y1 > top + PSX_SCREEN_H - 1 ? top + PSX_SCREEN_H - 1 : g->clip_y1;
  t->grow = e;
  t->bar_l = s->buf[b].bar_l;
  t->bar_r = s->buf[b].bar_r;
  t->left = 0;
  t->right = PSX_SCREEN_W - 1;
  return true;
}

bool psx_scene_drawing(const Psx *p, int view) {
  const struct PsxScene *s = p->host.scene;
  if (!s || s->cur < 0) return false;
  return view == PSX_VIEW_FULL ? s->buf[s->cur].frame.wide || s->marks : s->mid && has_view(s, s->cur, view);
}

static int mid_offset(int view, int mid, int axis) {
  if (view == PSX_VIEW_FULL) return 0;
  return (mid + ((view - PSX_VIEW_MID) & axis ? 1 : 0)) >> 1;
}
int psx_scene_mid_x(int view, int mid) { return mid_offset(view, mid, PSX_HALF_X); }
int psx_scene_mid_y(int view, int mid) { return mid_offset(view, mid, PSX_HALF_Y); }

static uint8_t halves_of(int x, int y) { return (uint8_t)((x & 1 ? PSX_HALF_X : 0) | (y & 1 ? PSX_HALF_Y : 0)); }

void psx_scene_set_half(Psx *p, int half) {
  if (p->host.scene) p->host.scene->half = (uint8_t)half;
}

int psx_scene_targets(Psx *p, PsxTarget out[PSX_VIEWS]) {
  struct PsxScene *s = p->host.scene;
  int n = 0;
  if (s->cur < 0) return 0;
  PsxPrimMove m = {0};
  if (s->hooks.prim) s->hooks.prim(p, s->cur, s->node, &m);
  if (target(p, PSX_VIEW_FULL, &out[n])) {
    out[n].dx = m.x;
    out[n].dy = m.y;
    out[n].mark = m.mark;
    n++;
  }
  for (int v = PSX_VIEW_MID; v < PSX_VIEWS; v++) {
    if (!target(p, v, &out[n])) continue;
    out[n].dx = m.x + psx_scene_mid_x(v, m.mid_x);
    out[n].dy = m.y + psx_scene_mid_y(v, m.mid_y);
    out[n].mark = m.mark;
    out[n].half = halves_of(m.mid_x, m.mid_y);
    n++;
  }
  return n;
}

bool psx_scene_wide(const Psx *p) {
  const struct PsxScene *s = p->host.scene;
  return s && s->cur >= 0 && s->buf[s->cur].frame.wide;
}

void psx_scene_bars(Psx *p, int l, int r) {
  struct PsxScene *s = p->host.scene;
  if (!s || s->cur < 0) return;
  int b = s->cur, e = s->margin;
  s->buf[b].bar_l = l;
  s->buf[b].bar_r = r;
  for (int v = 0; v < PSX_VIEWS; v++)
    for (int y = 0; y < PSX_SCREEN_H && has_view(s, b, v); y++) {
      if (l > 0) memset(view_px(s, b, v, -e, y), 0, (size_t)l * 2);
      if (r > 0) memset(view_px(s, b, v, PSX_SCREEN_W + e - r, y), 0, (size_t)r * 2);
      if (l > 0) clear_marks(s, b, v, -e, y, l);
      if (r > 0) clear_marks(s, b, v, PSX_SCREEN_W + e - r, y, r);
    }
}

void psx_scene_sprite(Psx *p, int view, int x, int y, int size, uint32_t uv_clut, uint32_t mode, bool semi,
                      bool flip, uint8_t mark) {
  PsxTarget t;
  if (!target(p, view, &t)) return;
  t.mark = mark;
  t.half = p->host.scene->half;
  psx_raster_sprite(p, &t, x, y + buf_y(p->host.scene->cur), size, uv_clut, mode, semi, flip);
}

void psx_scene_fill(Psx *p, int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) {
  struct PsxScene *s = p->host.scene;
  for (int b = 0; b < 2; b++) {
    int32_t top = buf_y(b), y0 = y > top ? y : top, y1 = y + h < top + PSX_SCREEN_H ? y + h : top + PSX_SCREEN_H;
    int32_t x0 = x, x1 = x + w < PSX_SCREEN_W ? x + w : PSX_SCREEN_W;
    if (x0 >= x1 || y0 >= y1) continue;
    if (s->buf[b].frame.wide && x0 == 0 && x1 == PSX_SCREEN_W) {
      x0 = -PSX_MARGIN_MAX;
      x1 += PSX_MARGIN_MAX;
    }
    for (int v = 0; v < PSX_VIEWS; v++)
      for (int32_t j = y0; j < y1 && has_view(s, b, v); j++) {
        uint16_t *d = view_px(s, b, v, x0, j - top);
        for (int32_t i = 0; i < x1 - x0; i++) d[i] = c;
        clear_marks(s, b, v, x0, j - top, x1 - x0);
      }
  }
}

/* A VRAM mudou sem ser por desenho (imagem enviada ou copiada). */
void psx_scene_copied(Psx *p, int32_t x, int32_t y, int32_t w, int32_t h) {
  for (int b = 0; b < 2; b++) {
    int32_t top = buf_y(b), y0 = y > top ? y : top, y1 = y + h < top + PSX_SCREEN_H ? y + h : top + PSX_SCREEN_H;
    int32_t x1 = x + w < PSX_SCREEN_W ? x + w : PSX_SCREEN_W;
    if (x < x1 && y0 < y1) sync(p, b, x, y0 - top, x1, y1 - top);
  }
}

int psx_scene_shown(const Psx *p) {
  const PsxGpu *g = &p->gpu;
  if (g->disp_x != 0 || (g->disp_y != 0 && g->disp_y != PSX_SCREEN_H)) return -1;
  return g->disp_y ? 1 : 0;
}

uint32_t psx_scene_serial(const Psx *p) {
  int b = psx_scene_shown(p);
  return b >= 0 && p->host.scene ? p->host.scene->buf[b].serial : 0;
}

static uint32_t rgba(uint32_t c) {
  uint32_t r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
  return 0xFF000000u | (r << 3 | r >> 2) | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2) << 16;
}

/* A tela b saiu das listas de desenho do jogo e está à mostra? */
static bool drawn(const Psx *p, int b) {
  return b >= 0 && p->host.scene->buf[b].valid && !p->gpu.disp_off && !(p->gpu.disp_mode & 0x10);
}

bool psx_scene_marks(const Psx *p, int view, uint8_t *out) {
  const struct PsxScene *s = p->host.scene;
  int b = psx_scene_shown(p), w, h;
  psx_gpu_display_size(p, &w, &h);
  if (!s || !s->marks || w != PSX_SCREEN_W || h > PSX_SCREEN_H || !drawn(p, b)) return false;
  if (view == PSX_VIEW_MID && !s->mid) return false;
  int full = PSX_SCREEN_W + 2 * s->margin;
  for (int y = 0; y < h; y++)
    memcpy(out + y * full, &s->buf[b].marks[view][y * IMAGE_W + PSX_MARGIN_MAX - s->margin], (size_t)full);
  return true;
}

/* Um elemento em posição P (em meios pixels) ocupa as metades P e P + 1 da
 * imagem dobrada. Com P ímpar, a metade par de cada pixel vem da view em que ele
 * foi para cima, e a ímpar da outra. */
bool psx_scene_detail(const Psx *p, uint32_t *out, uint8_t *marks) {
  const struct PsxScene *s = p->host.scene;
  int b = psx_scene_shown(p), w, h;
  psx_gpu_display_size(p, &w, &h);
  if (!s || !s->mid || w != PSX_SCREEN_W || h > PSX_SCREEN_H || !drawn(p, b) || !s->buf[b].frame.halves) return false;
  const Buffer *f = &s->buf[b];
  const int full = PSX_SCREEN_W + 2 * s->margin;
  for (int y = 0; y < 2 * h; y++) {
    if ((y & 1) && !(f->frame.halves & PSX_HALF_Y)) { /* as duas metades são iguais */
      uint32_t *row = out + (size_t)y * 2 * full;
      memcpy(row, row - 2 * full, (size_t)full * 2 * sizeof(*row));
      if (marks) memcpy(marks + (size_t)y * 2 * full, marks + (size_t)(y - 1) * 2 * full, (size_t)full * 2);
      continue;
    }
    for (int sx = 0; sx < 2; sx++) {
      const int up = ((sx ? 0 : PSX_HALF_X) | (y & 1 ? 0 : PSX_HALF_Y)) & f->frame.halves;
      const size_t from = (size_t)((y >> 1) * IMAGE_W + PSX_MARGIN_MAX - s->margin), to = (size_t)y * 2 * full + sx;
      const uint16_t *px = &f->px[PSX_VIEW_MID + up][from];
      const uint8_t *half = &f->halves[PSX_VIEW_MID + up][from];
      for (int x = 0; x < full; x++) out[to + 2 * x] = rgba(px[x]) - ((uint32_t)half[x] << 24);
      if (!marks) continue;
      const uint8_t *codes = &f->marks[PSX_VIEW_MID + up][from];
      for (int x = 0; x < full; x++) marks[to + 2 * x] = codes[x];
    }
  }
  return true;
}

void psx_scene_image(const Psx *p, int view, uint32_t *out, int *w, int *h) {
  const struct PsxScene *s = p->host.scene;
  int e = s ? s->margin : 0, b = psx_scene_shown(p);
  psx_gpu_display_size(p, w, h);
  if (!s || *w != PSX_SCREEN_W || *h > PSX_SCREEN_H) {
    psx_gpu_display(p, out, *w);
    return;
  }
  const Buffer *f = b >= 0 ? &s->buf[b] : NULL;
  bool direct = !drawn(p, b) || (view == PSX_VIEW_FULL ? !f->frame.wide : !s->mid);
  int full = PSX_SCREEN_W + 2 * e;
  if (direct) {
    psx_gpu_display(p, out + e, full);
    for (int y = 0; y < *h; y++)
      for (int x = 0; x < e; x++) out[y * full + x] = out[y * full + full - 1 - x] = 0xFF000000u;
  } else {
    for (int y = 0; y < *h; y++) {
      const uint16_t *line = &f->px[view][y * IMAGE_W + PSX_MARGIN_MAX - e];
      uint32_t *o = out + y * full;
      for (int x = 0; x < full; x++) o[x] = rgba(line[x]);
    }
  }
  *w = full;
}

/*
 * GPU: comandos GP0 e GP1 e um rasterizador por software que desenha na VRAM
 * com as regras do hardware (borda direita e de baixo de fora, meia-transparência,
 * janela de textura, máscara e pontilhado). Escrito a partir da documentação
 * pública (psx-spx).
 */
#include "psx.h"
#include "psx_scene.h"

enum { GP0_IDLE, GP0_PARAMS, GP0_UPLOAD, GP0_DOWNLOAD, GP0_POLYLINE };

#define PIX(p, x, y) (p)->vram[(((uint32_t)(y)) & 511u) * PSX_VRAM_W + (((uint32_t)(x)) & 1023u)]

typedef struct Vert {
  int32_t x, y;
  int32_t c[3]; /* cor */
  int32_t u, v;
} Vert;

/* O que vale para a primitiva inteira. */
typedef struct Prim {
  bool textured, raw, semi, dither;
  int depth;           /* 0: 4 bits, 1: 8 bits, 2: 15 bits */
  uint32_t tx, ty;     /* página */
  uint32_t cx, cy;     /* CLUT */
  int blend;
  uint8_t and_u, or_u, and_v, or_v; /* janela de textura */
  uint16_t set_mask, check_mask;
} Prim;

static inline int32_t s11(uint32_t v) { return (int32_t)(v << 21) >> 21; }
static inline int32_t min3(int32_t a, int32_t b, int32_t c) { return a < b ? (a < c ? a : c) : (b < c ? b : c); }
static inline int32_t max3(int32_t a, int32_t b, int32_t c) { return a > b ? (a > c ? a : c) : (b > c ? b : c); }

/* Bits da página que valem: o 11 desliga a textura e só entra depois do GP1(09). */
static uint32_t mode_bits(const PsxGpu *g) { return (g->stat_extra & 1) ? 0xFFFu : 0x7FFu; }

static void prim_init(const Psx *p, Prim *q, uint32_t cmd, uint32_t mode, uint32_t clut) {
  const PsxGpu *g = &p->gpu;
  memset(q, 0, sizeof(*q));
  q->textured = (cmd >> 2) & 1;
  q->semi = (cmd >> 1) & 1;
  q->raw = cmd & 1;
  q->depth = (int)((mode >> 7) & 3);
  if (q->depth == 3) q->depth = 2;
  q->tx = (mode & 15) * 64;
  q->ty = ((mode >> 4) & 1) * 256;
  q->blend = (int)((mode >> 5) & 3);
  q->cx = (clut & 63) * 16;
  q->cy = (clut >> 6) & 511;
  q->and_u = (uint8_t)~(g->win_mask_x * 8);
  q->and_v = (uint8_t)~(g->win_mask_y * 8);
  q->or_u = (uint8_t)((g->win_off_x & g->win_mask_x) * 8);
  q->or_v = (uint8_t)((g->win_off_y & g->win_mask_y) * 8);
  q->set_mask = (g->stat_extra & 0x800u) ? 0x8000u : 0;
  q->check_mask = (g->stat_extra & 0x1000u) ? 0x8000u : 0;
}

static inline uint16_t texel(const Psx *p, const Prim *q, uint32_t u, uint32_t v) {
  u = (u & q->and_u) | q->or_u;
  v = (v & q->and_v) | q->or_v;
  if (q->depth == 0) {
    uint16_t w = PIX(p, q->tx + (u >> 2), q->ty + v);
    return PIX(p, q->cx + ((w >> ((u & 3) * 4)) & 15), q->cy);
  }
  if (q->depth == 1) {
    uint16_t w = PIX(p, q->tx + (u >> 1), q->ty + v);
    return PIX(p, q->cx + ((w >> ((u & 1) * 8)) & 255), q->cy);
  }
  return PIX(p, q->tx + u, q->ty + v);
}

static inline uint16_t blend(uint16_t b, uint16_t f, int mode) {
  int br = b & 31, bg = (b >> 5) & 31, bb = (b >> 10) & 31;
  int fr = f & 31, fg = (f >> 5) & 31, fb = (f >> 10) & 31;
  switch (mode) {
    case 0: br = (br + fr) >> 1; bg = (bg + fg) >> 1; bb = (bb + fb) >> 1; break;
    case 1: br += fr; bg += fg; bb += fb; break;
    case 2: br -= fr; bg -= fg; bb -= fb; break;
    default: br += fr >> 2; bg += fg >> 2; bb += fb >> 2; break;
  }
  br = br < 0 ? 0 : br > 31 ? 31 : br;
  bg = bg < 0 ? 0 : bg > 31 ? 31 : bg;
  bb = bb < 0 ? 0 : bb > 31 ? 31 : bb;
  return (uint16_t)(br | (bg << 5) | (bb << 10) | (f & 0x8000u));
}

static const int8_t k_dither[4][4] = {{-4, 0, -3, 1}, {2, -2, 3, -1}, {-3, 1, -4, 0}, {3, -1, 2, -2}};

static inline uint32_t to5(int32_t v, int d) {
  v = (v + d) >> 3;
  return (uint32_t)(v < 0 ? 0 : v > 31 ? 31 : v);
}

/* Cor de um pixel. false: transparente. c: cor de 8 bits por canal. */
static inline bool shade(const Psx *p, const Prim *q, int32_t x, int32_t y, const int32_t c[3], uint32_t u, uint32_t v,
                         uint16_t *out, bool *semi) {
  int d = q->dither ? k_dither[y & 3][x & 3] : 0;
  if (q->textured) {
    uint16_t t = texel(p, q, u & 255, v & 255);
    if (!t) return false;
    *semi = q->semi && (t & 0x8000u);
    if (q->raw) {
      *out = t;
      return true;
    }
    int32_t r = ((t & 31) * c[0]) >> 4, g = (((t >> 5) & 31) * c[1]) >> 4, b = (((t >> 10) & 31) * c[2]) >> 4;
    *out = (uint16_t)(to5(r, d) | (to5(g, d) << 5) | (to5(b, d) << 10) | (t & 0x8000u));
    return true;
  }
  *semi = q->semi;
  *out = (uint16_t)(to5(c[0], d) | (to5(c[1], d) << 5) | (to5(c[2], d) << 10));
  return true;
}

static inline void put_one(const PsxTarget *to, const Prim *q, int32_t at, uint16_t col, bool semi) {
  uint16_t *dst = &to->px[to->org + at];
  if (*dst & q->check_mask) return;
  if (to->marks && (!semi || (to->mark & PSX_MARK_SOLID))) to->marks[to->org + at] = to->mark;
  if (to->halves && !semi) to->halves[to->org + at] = to->half;
  if (semi) col = blend(*dst, col, q->blend);
  *dst = col | q->set_mask;
}
static inline void put(const PsxTarget *to, const Prim *q, int32_t x, int32_t y, uint16_t col, bool semi) {
  const int32_t at = y * to->pitch + x;
  if (!to->all_n) {
    put_one(to, q, at, col, semi);
    return;
  }
  const bool inside = x >= to->in_x0 && x <= to->in_x1 && y >= to->in_y0 && y <= to->in_y1;
  for (int i = 0; i < to->all_n; i++) {
    const PsxTarget *t = &to->all[i];
    if (inside || (x >= t->x0 && x <= t->x1 && y >= t->y0 && y <= t->y1)) put_one(t, q, at, col, semi);
  }
}

/* Divisão arredondada para cima, com den > 0. */
static inline int32_t ceil_div(int64_t num, int64_t den) {
  int64_t r = num / den;
  if (num % den > 0) r++;
  return (int32_t)r;
}

static void triangle(const Psx *p, const PsxTarget *to, const Prim *q, const Vert *a, const Vert *b, const Vert *c) {
  const Vert *t;
  int32_t x0 = min3(a->x, b->x, c->x), x1 = max3(a->x, b->x, c->x);
  int32_t y0 = min3(a->y, b->y, c->y), y1 = max3(a->y, b->y, c->y);
  if (x1 - x0 >= 1024 || y1 - y0 >= 512 || y0 == y1) return;
  int64_t area = (int64_t)(b->x - a->x) * (c->y - a->y) - (int64_t)(c->x - a->x) * (b->y - a->y);
  if (area == 0) return;

  /* Quanto cada atributo anda por pixel. O console guarda 12 bits de fração e
   * parte do vértice mais à esquerda; o corte dos passos aparece na imagem
   * (ps1-tests, gpu/uv-interpolation e gpu/triangle). */
  const Vert *o = a;
  if (b->x <= a->x) o = c->x <= b->x ? c : b;
  else if (c->x < a->x) o = c;
  int32_t base[5], dx[5], dy[5];
  {
    const int32_t va[5] = {a->c[0], a->c[1], a->c[2], a->u, a->v};
    const int32_t vb[5] = {b->c[0], b->c[1], b->c[2], b->u, b->v};
    const int32_t vc[5] = {c->c[0], c->c[1], c->c[2], c->u, c->v};
    const int32_t vo[5] = {o->c[0], o->c[1], o->c[2], o->u, o->v};
    for (int i = 0; i < 5; i++) {
      int64_t ab = vb[i] - va[i], ac = vc[i] - va[i];
      base[i] = vo[i] * 4096 + 2048;
      dx[i] = (int32_t)((ab * (c->y - a->y) - ac * (b->y - a->y)) * 4096 / area);
      dy[i] = (int32_t)((ac * (b->x - a->x) - ab * (c->x - a->x)) * 4096 / area);
    }
  }
  int32_t ox = o->x, oy = o->y;

  /* Vértices de cima para baixo. */
  const Vert *v0 = a, *v1 = b, *v2 = c;
#define SWAP(m, n) (t = m, m = n, n = t)
  if (v1->y < v0->y) SWAP(v0, v1);
  if (v2->y < v1->y) SWAP(v1, v2);
  if (v1->y < v0->y) SWAP(v0, v1);
#undef SWAP
  int32_t top = y0 > to->y0 ? y0 : to->y0;
  int32_t bottom = y1 < to->y1 + 1 ? y1 : to->y1 + 1;
  for (int32_t y = top; y < bottom; y++) {
    /* Aresta longa (v0 a v2) e a curta desta linha. */
    int32_t xl = ceil_div((int64_t)(v2->x - v0->x) * (y - v0->y), v2->y - v0->y) + v0->x, xr;
    if (y < v1->y) xr = ceil_div((int64_t)(v1->x - v0->x) * (y - v0->y), v1->y - v0->y) + v0->x;
    else xr = ceil_div((int64_t)(v2->x - v1->x) * (y - v1->y), v2->y - v1->y) + v1->x;
    if (xl > xr) {
      int32_t s = xl;
      xl = xr;
      xr = s;
    }
    if (xl < to->x0) xl = to->x0;
    if (xr > to->x1 + 1) xr = to->x1 + 1;
    if (xl >= xr) continue;
    int32_t at[5];
    for (int i = 0; i < 5; i++)
      at[i] = (int32_t)((uint32_t)base[i] + (uint32_t)dx[i] * (uint32_t)(xl - ox) + (uint32_t)dy[i] * (uint32_t)(y - oy));
    for (int32_t x = xl; x < xr; x++) {
      int32_t col[3];
      uint16_t out;
      bool semi;
      for (int i = 0; i < 3; i++) {
        int32_t k = at[i] >> 12;
        col[i] = k < 0 ? 0 : k > 255 ? 255 : k;
      }
      if (shade(p, q, x, y, col, (uint32_t)(at[3] >> 12), (uint32_t)(at[4] >> 12), &out, &semi)) put(to, q, x, y, out, semi);
      for (int i = 0; i < 5; i++) at[i] = (int32_t)((uint32_t)at[i] + (uint32_t)dx[i]);
    }
  }
}

static void color_of(Vert *v, uint32_t w) {
  v->c[0] = w & 255;
  v->c[1] = (w >> 8) & 255;
  v->c[2] = (w >> 16) & 255;
}
static void pos_of(const Psx *p, Vert *v, uint32_t w) {
  v->x = s11((uint32_t)(s11(w) + p->gpu.off_x));
  v->y = s11((uint32_t)(s11(w >> 16) + p->gpu.off_y));
}

/* Uma primitiva lisa que cobre a tela de lado a lado (fundo, clarão, escurecer)
 * cobre também as margens da imagem larga. */
static void grow_sides(const PsxTarget *to, uint32_t cmd, uint32_t mode, int32_t *l, int32_t *r) {
  bool lighter = (cmd & 2) && ((mode >> 5) & 1); /* soma: não pode clarear a tarja */
  *l = to->grow - (lighter ? to->bar_l : 0);
  *r = to->grow - (lighter ? to->bar_r : 0);
}
static void grow_poly(const PsxTarget *to, Vert *v, int n, uint32_t cmd, uint32_t mode) {
  int32_t lo = v[0].x, hi = v[0].x;
  for (int i = 1; i < n; i++) {
    if (v[i].x < lo) lo = v[i].x;
    if (v[i].x > hi) hi = v[i].x;
  }
  if (lo > to->left || hi < to->right) return;
  int32_t l, r;
  grow_sides(to, cmd, mode, &l, &r);
  for (int i = 0; i < n; i++) {
    if (v[i].x <= to->left) v[i].x -= l;
    else if (v[i].x >= to->right) v[i].x += r;
  }
}

static void draw_poly(Psx *p, const PsxTarget *to) {
  PsxGpu *g = &p->gpu;
  const uint32_t *f = g->fifo;
  uint32_t cmd = f[0] >> 24;
  bool gouraud = cmd & 0x10, quad = cmd & 8, tex = cmd & 4;
  int n = quad ? 4 : 3;
  uint32_t clut = 0, i = 0;
  Vert v[4];
  Prim q;
  memset(v, 0, sizeof(v));
  for (int k = 0; k < n; k++) {
    if (k == 0 || gouraud) color_of(&v[k], f[i++]);
    else memcpy(v[k].c, v[0].c, sizeof(v[k].c));
    pos_of(p, &v[k], f[i++]);
    if (tex) {
      uint32_t w = f[i++];
      v[k].u = w & 255;
      v[k].v = (w >> 8) & 255;
      if (k == 0) clut = w >> 16;
      if (k == 1) g->mode = (g->mode & ~0x9FFu) | ((w >> 16) & mode_bits(g) & 0x9FFu); /* a página fica valendo */
    }
  }
  prim_init(p, &q, cmd, g->mode, clut);
  q.dither = (g->mode & 0x200u) && (gouraud || (tex && !q.raw));
  if (to->grow && !tex) grow_poly(to, v, n, cmd, g->mode);
  for (int k = 0; k < n; k++) {
    v[k].x += to->dx;
    v[k].y += to->dy;
  }
  triangle(p, to, &q, &v[0], &v[1], &v[2]);
  if (quad) triangle(p, to, &q, &v[1], &v[2], &v[3]);
}

/* Um retângulo de textura ou liso, com o canto em v. */
static void rect(const Psx *p, const PsxTarget *to, const Prim *q, const Vert *v, int32_t w, int32_t h, int32_t du,
                 int32_t dv) {
  for (int32_t y = 0; y < h; y++) {
    int32_t py = v->y + y;
    if (py < to->y0 || py > to->y1) continue;
    int32_t first = to->x0 > v->x ? to->x0 - v->x : 0;
    int32_t last = to->x1 - v->x + 1 < w ? to->x1 - v->x + 1 : w;
    for (int32_t x = first; x < last; x++) {
      uint16_t out;
      bool semi;
      if (shade(p, q, v->x + x, py, v->c, (uint32_t)(v->u + x * du), (uint32_t)(v->v + y * dv), &out, &semi))
        put(to, q, v->x + x, py, out, semi);
    }
  }
}

static void draw_rect(Psx *p, const PsxTarget *to) {
  PsxGpu *g = &p->gpu;
  const uint32_t *f = g->fifo;
  uint32_t cmd = f[0] >> 24, i = 2, clut = 0;
  Vert v;
  Prim q;
  int32_t w, h;
  memset(&v, 0, sizeof(v));
  color_of(&v, f[0]);
  pos_of(p, &v, f[1]);
  if (cmd & 4) {
    v.u = f[i] & 255;
    v.v = (f[i] >> 8) & 255;
    clut = f[i] >> 16;
    i++;
  }
  switch ((cmd >> 3) & 3) {
    case 0: w = f[i] & 1023; h = (f[i] >> 16) & 511; break;
    case 1: w = h = 1; break;
    case 2: w = h = 8; break;
    default: w = h = 16; break;
  }
  if (to->grow && !(cmd & 4) && v.x <= to->left && v.x + w >= to->right) {
    int32_t l, r;
    grow_sides(to, cmd, g->mode, &l, &r);
    v.x -= l;
    w += l + r;
  }
  v.x += to->dx;
  v.y += to->dy;
  if (g->rect_flip_x) v.u |= 1; /* espelhado, o console começa sempre num ímpar */
  prim_init(p, &q, cmd, g->mode, clut);
  rect(p, to, &q, &v, w, h, g->rect_flip_x ? -1 : 1, g->rect_flip_y ? -1 : 1);
}

void psx_raster_sprite(const Psx *p, const PsxTarget *to, int32_t x, int32_t y, int32_t size, uint32_t uv_clut,
                       uint32_t mode, bool semi, bool flip) {
  Vert v = {x + to->dx, y + to->dy, {128, 128, 128}, (int32_t)(uv_clut & 255), (int32_t)((uv_clut >> 8) & 255)};
  Prim q;
  prim_init(p, &q, semi ? 0x67u : 0x65u, mode, uv_clut >> 16);
  if (flip) v.u += size - 1;
  rect(p, to, &q, &v, size, size, flip ? -1 : 1, 1);
}

/* Passo de uma linha em 32 bits de fração, arredondado para longe do zero. */
static int64_t line_step(int32_t delta, int32_t n) {
  int64_t v = (int64_t)delta * ((int64_t)1 << 32);
  return n ? (v + (delta < 0 ? 1 - n : delta > 0 ? n - 1 : 0)) / n : 0;
}

static void draw_line(Psx *p, const PsxTarget *to, uint32_t cmd, uint32_t c0, uint32_t p0, uint32_t c1, uint32_t p1) {
  PsxGpu *g = &p->gpu;
  Vert a, b;
  Prim q;
  color_of(&a, c0);
  color_of(&b, (cmd & 0x10) ? c1 : c0);
  pos_of(p, &a, p0);
  pos_of(p, &b, p1);
  a.x += to->dx;
  a.y += to->dy;
  b.x += to->dx;
  b.y += to->dy;
  int32_t dx = b.x - a.x, dy = b.y - a.y;
  int32_t ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, n = ax > ay ? ax : ay;
  if (ax >= 1024 || ay >= 512) return;
  prim_init(p, &q, cmd & ~5u, g->mode, 0);
  q.dither = (g->mode & 0x200u) != 0;
  /* Sempre da esquerda para a direita; no meio exato entre dois pixels fica o
   * de trás. */
  if (n && a.x >= b.x) {
    Vert t = a;
    a = b;
    b = t;
    dx = -dx;
    dy = -dy;
  }
  const int64_t half = (int64_t)1 << 31, bias = 1024;
  int64_t sx = line_step(dx, n), sy = line_step(dy, n), fx = half - bias, fy = half - (dy < 0 ? bias : 0);
  for (int32_t i = 0; i <= n; i++, fx += sx, fy += sy) {
    int32_t col[3], x = a.x + (int32_t)(fx >> 32), y = a.y + (int32_t)(fy >> 32);
    if (x < to->x0 || x > to->x1 || y < to->y0 || y > to->y1) continue;
    for (int k = 0; k < 3; k++) col[k] = (a.c[k] * 4096 + 2048 + (n ? (b.c[k] - a.c[k]) * 4096 / n : 0) * i) >> 12;
    uint16_t out;
    bool semi;
    if (shade(p, &q, x, y, col, 0, 0, &out, &semi)) put(to, &q, x, y, out, semi);
  }
}

/* A VRAM, com o recorte e sem deslocamento: o que o console faz. */
static PsxTarget vram_target(Psx *p) {
  const PsxGpu *g = &p->gpu;
  PsxTarget t = {.px = p->vram, .pitch = PSX_VRAM_W, .x0 = g->clip_x0, .y0 = g->clip_y0, .x1 = g->clip_x1, .y1 = g->clip_y1};
  return t;
}

/* Faz a primitiva da fila na VRAM e nas imagens à parte (psx_scene.c). */
static void draw_to(Psx *p, const PsxTarget *to, uint32_t cmd, const uint32_t line[4]) {
  if (cmd < 0x40) draw_poly(p, to);
  else if (cmd < 0x60) draw_line(p, to, cmd, line[0], line[1], line[2], line[3]);
  else draw_rect(p, to);
}
/* Uma só primitiva para as n imagens de all (PsxTarget.all). */
static void join_targets(PsxTarget *out, PsxTarget *all, int n) {
  *out = all[0];
  out->all = all;
  out->all_n = n;
  out->in_x0 = out->x0, out->in_y0 = out->y0, out->in_x1 = out->x1, out->in_y1 = out->y1;
  for (int i = 1; i < n; i++) {
    PsxTarget *t = &all[i];
    const int32_t dx = t->dx - out->dx, dy = t->dy - out->dy;
    t->org += dy * t->pitch + dx;
    t->x0 -= dx, t->x1 -= dx, t->y0 -= dy, t->y1 -= dy;
    if (t->x0 < out->x0) out->x0 = t->x0;
    if (t->x1 > out->x1) out->x1 = t->x1;
    if (t->y0 < out->y0) out->y0 = t->y0;
    if (t->y1 > out->y1) out->y1 = t->y1;
    if (t->x0 > out->in_x0) out->in_x0 = t->x0;
    if (t->x1 < out->in_x1) out->in_x1 = t->x1;
    if (t->y0 > out->in_y0) out->in_y0 = t->y0;
    if (t->y1 < out->in_y1) out->in_y1 = t->y1;
  }
}
static void draw(Psx *p, uint32_t cmd, const uint32_t line[4]) {
  PsxTarget t = vram_target(p), extra[PSX_VIEWS];
  draw_to(p, &t, cmd, line);
  if (!p->host.scene) return;
  int n = psx_scene_targets(p, extra);
  if (!n) return;
  if (n > 1) join_targets(&t, extra, n);
  else t = extra[0];
  draw_to(p, &t, cmd, line);
}

static void fill_vram(Psx *p) {
  const uint32_t *f = p->gpu.fifo;
  uint32_t x = f[1] & 0x3F0u, y = (f[1] >> 16) & 511, w = ((f[2] & 1023) + 15) & ~15u, h = (f[2] >> 16) & 511;
  uint16_t c = (uint16_t)(((f[0] >> 3) & 31) | (((f[0] >> 11) & 31) << 5) | (((f[0] >> 19) & 31) << 10));
  for (uint32_t j = 0; j < h; j++)
    for (uint32_t i = 0; i < w; i++) PIX(p, x + i, y + j) = c;
  if (p->host.scene) psx_scene_fill(p, (int32_t)x, (int32_t)y, (int32_t)w, (int32_t)h, c);
}

static void copy_vram(Psx *p) {
  const uint32_t *f = p->gpu.fifo;
  uint32_t sx = f[1] & 1023, sy = (f[1] >> 16) & 511, dx = f[2] & 1023, dy = (f[2] >> 16) & 511;
  uint32_t w = ((f[3] - 1) & 1023) + 1, h = (((f[3] >> 16) - 1) & 511) + 1;
  uint16_t set = (p->gpu.stat_extra & 0x800u) ? 0x8000u : 0, check = (p->gpu.stat_extra & 0x1000u) ? 0x8000u : 0;
  uint16_t line[1024];
  for (uint32_t j = 0; j < h; j++) {
    for (uint32_t i = 0; i < w; i++) line[i] = PIX(p, sx + i, sy + j);
    for (uint32_t i = 0; i < w; i++) {
      uint16_t *d = &PIX(p, dx + i, dy + j);
      if (!(*d & check)) *d = line[i] | set;
    }
  }
  if (p->host.scene) psx_scene_copied(p, (int32_t)dx, (int32_t)dy, (int32_t)w, (int32_t)h);
}

static void begin_transfer(Psx *p, uint8_t state) {
  PsxGpu *g = &p->gpu;
  g->xfer_x = g->fifo[1] & 1023;
  g->xfer_y = (g->fifo[1] >> 16) & 511;
  g->xfer_w = ((g->fifo[2] - 1) & 1023) + 1;
  g->xfer_h = (((g->fifo[2] >> 16) - 1) & 511) + 1;
  g->xfer_cx = g->xfer_cy = 0;
  g->state = state;
}
static bool transfer_next(PsxGpu *g) {
  if (++g->xfer_cx < g->xfer_w) return true;
  g->xfer_cx = 0;
  if (++g->xfer_cy < g->xfer_h) return true;
  g->state = GP0_IDLE;
  return false;
}
static void upload_word(Psx *p, uint32_t v) {
  PsxGpu *g = &p->gpu;
  uint16_t set = (g->stat_extra & 0x800u) ? 0x8000u : 0, check = (g->stat_extra & 0x1000u) ? 0x8000u : 0;
  for (int i = 0; i < 2; i++) {
    uint16_t *d = &PIX(p, g->xfer_x + g->xfer_cx, g->xfer_y + g->xfer_cy);
    if (!(*d & check)) *d = (uint16_t)(v >> (16 * i)) | set;
    if (!transfer_next(g)) {
      if (p->host.scene)
        psx_scene_copied(p, (int32_t)g->xfer_x, (int32_t)g->xfer_y, (int32_t)g->xfer_w, (int32_t)g->xfer_h);
      return;
    }
  }
}

/* Palavras de cada comando. */
static uint32_t gp0_words(uint32_t cmd) {
  if (cmd >= 0x20 && cmd < 0x40) {
    uint32_t n = (cmd & 8) ? 4 : 3;
    return 1 + n + ((cmd & 4) ? n : 0) + ((cmd & 0x10) ? n - 1 : 0);
  }
  if (cmd >= 0x40 && cmd < 0x60) return (cmd & 0x10) ? 4 : 3;
  if (cmd >= 0x60 && cmd < 0x80) return 2 + ((cmd & 4) ? 1 : 0) + (((cmd >> 3) & 3) == 0 ? 1 : 0);
  if (cmd >= 0x80 && cmd < 0xA0) return 4;
  if (cmd >= 0xA0 && cmd < 0xE0) return 3;
  return cmd == 0x02 ? 3 : 1;
}

static void gp0_env(Psx *p, uint32_t cmd, uint32_t v) {
  PsxGpu *g = &p->gpu;
  switch (cmd) {
    case 0xE1:
      g->mode = v & mode_bits(g);
      g->rect_flip_x = (v >> 12) & 1;
      g->rect_flip_y = (v >> 13) & 1;
      break;
    case 0xE2:
      g->win_mask_x = v & 31;
      g->win_mask_y = (v >> 5) & 31;
      g->win_off_x = (v >> 10) & 31;
      g->win_off_y = (v >> 15) & 31;
      break;
    case 0xE3:
      g->clip_x0 = v & 1023;
      g->clip_y0 = (v >> 10) & 511;
      break;
    case 0xE4:
      g->clip_x1 = v & 1023;
      g->clip_y1 = (v >> 10) & 511;
      break;
    case 0xE5:
      g->off_x = s11(v);
      g->off_y = s11(v >> 11);
      if (p->host.scene) psx_scene_begin(p);
      break;
    case 0xE6: g->stat_extra = (g->stat_extra & ~0x1800u) | ((v & 3) << 11); break;
    case 0x1F:
      g->stat_extra |= 1u << 24;
      psx_irq_raise(p, PSX_IRQ_GPU);
      break;
    default: break;
  }
}

static void gp0_run(Psx *p) {
  PsxGpu *g = &p->gpu;
  uint32_t cmd = g->cmd;
  g->state = GP0_IDLE;
  if (cmd == 0x02) fill_vram(p);
  else if (cmd < 0x20) gp0_env(p, cmd, g->fifo[0]);
  else if (cmd < 0x40) draw(p, cmd, NULL);
  else if (cmd < 0x60) {
    bool gouraud = cmd & 0x10;
    uint32_t c1 = gouraud ? g->fifo[2] : g->fifo[0], p1 = g->fifo[gouraud ? 3 : 2];
    const uint32_t line[4] = {g->fifo[0], g->fifo[1], c1, p1};
    draw(p, cmd, line);
    if (cmd & 8) {
      g->line_color = c1;
      g->line_xy = p1;
      g->line_has_prev = false; /* espera a cor do próximo ponto */
      g->state = GP0_POLYLINE;
    }
  } else if (cmd < 0x80) draw(p, cmd, NULL);
  else if (cmd < 0xA0) copy_vram(p);
  else if (cmd < 0xC0) begin_transfer(p, GP0_UPLOAD);
  else if (cmd < 0xE0) begin_transfer(p, GP0_DOWNLOAD);
  else gp0_env(p, cmd, g->fifo[0]);
}

static void polyline_word(Psx *p, uint32_t v) {
  PsxGpu *g = &p->gpu;
  bool gouraud = g->cmd & 0x10;
  if (!g->line_has_prev && (v & 0xF000F000u) == 0x50005000u) {
    g->state = GP0_IDLE;
    return;
  }
  if (gouraud && !g->line_has_prev) {
    g->fifo[0] = v;
    g->line_has_prev = true;
    return;
  }
  uint32_t c1 = gouraud ? g->fifo[0] : g->line_color;
  const uint32_t line[4] = {g->line_color, g->line_xy, c1, v};
  draw(p, g->cmd, line);
  g->line_color = c1;
  g->line_xy = v;
  g->line_has_prev = false;
}

void psx_gpu_gp0(Psx *p, uint32_t v) {
  PsxGpu *g = &p->gpu;
  switch (g->state) {
    case GP0_UPLOAD: upload_word(p, v); return;
    case GP0_POLYLINE: polyline_word(p, v); return;
    case GP0_PARAMS: break;
    default:
      g->cmd = (uint8_t)(v >> 24);
      g->fifo_n = 0;
      g->fifo_need = gp0_words(g->cmd);
      g->state = GP0_PARAMS;
      break;
  }
  g->fifo[g->fifo_n++] = v;
  if (g->fifo_n == g->fifo_need) gp0_run(p);
}

void psx_gpu_gp1(Psx *p, uint32_t v) {
  PsxGpu *g = &p->gpu;
  switch ((v >> 24) & 0x3F) {
    case 0x00: psx_gpu_reset(p); break;
    case 0x01:
      g->state = GP0_IDLE;
      g->fifo_n = 0;
      break;
    case 0x02: g->stat_extra &= ~(1u << 24); break;
    case 0x03: g->disp_off = v & 1; break;
    case 0x04: g->dma_dir = v & 3; break;
    case 0x05:
      g->disp_x = v & 0x3FE;
      g->disp_y = (v >> 10) & 511;
      break;
    case 0x06:
      g->disp_x1 = v & 0xFFF;
      g->disp_x2 = (v >> 12) & 0xFFF;
      break;
    case 0x07:
      g->disp_y1 = v & 1023;
      g->disp_y2 = (v >> 10) & 1023;
      break;
    case 0x08: g->disp_mode = v & 0xFF; break;
    case 0x09: g->stat_extra = (g->stat_extra & ~1u) | (v & 1); break;
    default:
      if (((v >> 24) & 0x30) == 0x10) {
        switch (v & 15) {
          case 2: g->read_latch = g->win_mask_x | (g->win_mask_y << 5) | (g->win_off_x << 10) | ((uint32_t)g->win_off_y << 15); break;
          case 3: g->read_latch = (uint32_t)g->clip_x0 | ((uint32_t)g->clip_y0 << 10); break;
          case 4: g->read_latch = (uint32_t)g->clip_x1 | ((uint32_t)g->clip_y1 << 10); break;
          case 5: g->read_latch = ((uint32_t)g->off_x & 0x7FF) | (((uint32_t)g->off_y & 0x7FF) << 11); break;
          case 7: g->read_latch = 2; break;
          default: break;
        }
      }
      break;
  }
}

uint32_t psx_gpu_read(Psx *p) {
  PsxGpu *g = &p->gpu;
  if (g->state != GP0_DOWNLOAD) return g->read_latch;
  uint32_t v = 0;
  for (int i = 0; i < 2; i++) {
    v |= (uint32_t)PIX(p, g->xfer_x + g->xfer_cx, g->xfer_y + g->xfer_cy) << (16 * i);
    if (!transfer_next(g)) break;
  }
  g->read_latch = v;
  return v;
}

uint32_t psx_gpu_stat(Psx *p) {
  const PsxGpu *g = &p->gpu;
  uint32_t v = (g->mode & 0x7FFu) | (g->stat_extra & 0x1001800u) | ((g->mode & 0x800u) << 4);
  uint64_t line = (p->cycles - p->frame_start) * PSX_LINES / PSX_FRAME_CYCLES;
  bool interlaced = g->disp_mode & 0x20, odd;
  if (!interlaced || g->field) v |= 1u << 13;
  v |= (g->disp_mode & 0x40u) << 10 | (g->disp_mode & 0x3Fu) << 17;
  if (g->disp_off) v |= 1u << 23;
  v |= 7u << 26; /* pronta para comando, leitura e DMA */
  v |= g->dma_dir << 29;
  if (g->dma_dir) v |= 1u << 25;
  if (interlaced && (g->disp_mode & 4)) odd = g->field;
  else odd = line & 1;
  if (odd && line >= PSX_VBLANK_LINES) v |= 0x80000000u;
  return v;
}

void psx_gpu_reset(Psx *p) {
  PsxGpu *g = &p->gpu;
  uint32_t field = g->field;
  memset(g, 0, sizeof(*g));
  g->field = field;
  g->disp_off = true;
  g->disp_x1 = 0x200;
  g->disp_x2 = 0xC00;
  g->disp_y1 = 0x10;
  g->disp_y2 = 0x100;
}

void psx_gpu_display_size(const Psx *p, int *w, int *h) {
  static const int width[4] = {256, 320, 512, 640};
  static const int div[4] = {10, 8, 5, 4};
  const PsxGpu *g = &p->gpu;
  bool w368 = g->disp_mode & 0x40;
  int full = w368 ? 368 : width[g->disp_mode & 3], d = w368 ? 7 : div[g->disp_mode & 3];
  int n = ((int)(g->disp_x2 - g->disp_x1) / d + 2) & ~3;
  int lines = (int)g->disp_y2 - (int)g->disp_y1;
  if (n <= 0 || n > full) n = full;
  if (lines <= 0 || lines > 240) lines = 240;
  if ((g->disp_mode & 0x24) == 0x24) lines *= 2;
  *w = n;
  *h = lines;
}

void psx_gpu_display(const Psx *p, uint32_t *out, int pitch) {
  const PsxGpu *g = &p->gpu;
  int w, h;
  psx_gpu_display_size(p, &w, &h);
  for (int y = 0; y < h; y++) {
    uint32_t *o = out + (size_t)y * (size_t)pitch;
    const uint16_t *line = &p->vram[((g->disp_y + (uint32_t)y) & 511u) * PSX_VRAM_W];
    if (g->disp_off) {
      for (int x = 0; x < w; x++) o[x] = 0xFF000000u;
    } else if (g->disp_mode & 0x10) {
      const uint8_t *b = (const uint8_t *)line;
      for (int x = 0; x < w; x++) {
        uint32_t at = g->disp_x * 2 + (uint32_t)x * 3;
        o[x] = 0xFF000000u | b[at & 2047] | ((uint32_t)b[(at + 1) & 2047] << 8) | ((uint32_t)b[(at + 2) & 2047] << 16);
      }
    } else {
      for (int x = 0; x < w; x++) {
        uint32_t c = line[(g->disp_x + (uint32_t)x) & 1023u];
        uint32_t r = c & 31, gr = (c >> 5) & 31, b = (c >> 10) & 31;
        o[x] = 0xFF000000u | (r << 3 | r >> 2) | (gr << 3 | gr >> 2) << 8 | (b << 3 | b >> 2) << 16;
      }
    }
  }
}

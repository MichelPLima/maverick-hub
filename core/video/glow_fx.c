/* Ver glow_fx.h. */
#include "video/glow_fx.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *const glow_level_values[] = {"off", "soft", "normal", "strong", NULL};
const char *const glow_level_labels[] = {"Desligado", "Suave", "Normal", "Forte", NULL};
static const float k_strength[] = {0.0f, 0.6f, 1.0f, 1.6f};

/* --- opções ------------------------------------------------------------------ */

static const struct {
  const char *name;
  size_t at;
} k_switches[] = {
    {"glow_world", offsetof(GlowOptions, world)},     {"charge_aura", offsetof(GlowOptions, aura)},
    {"dash_trail", offsetof(GlowOptions, trail)},     {"scene_light", offsetof(GlowOptions, light)},
    {"glow_scenery", offsetof(GlowOptions, scenery)}, {"depth", offsetof(GlowOptions, depth)},
    {"x_shadow", offsetof(GlowOptions, shadow)},
};
#define SWITCHES (sizeof(k_switches) / sizeof(k_switches[0]))

bool glow_options_apply(GlowOptions *g, const Options *o, const char *key) {
  const char *k = strstr(key, ".visual.");
  if (!k) return false;
  k += strlen(".visual.");
  if (strcmp(k, "glow") == 0) {
    const char *name = options_get(o, key, "off");
    g->level = 0;
    for (int i = 0; glow_level_values[i]; i++)
      if (strcmp(name, glow_level_values[i]) == 0) g->level = i;
    return true;
  }
  for (size_t i = 0; i < SWITCHES; i++)
    if (strcmp(k, k_switches[i].name) == 0) {
      *(bool *)((char *)g + k_switches[i].at) = options_get_bool(o, key, false);
      return true;
    }
  return false;
}

void glow_options_load(GlowOptions *g, const Options *o, const char *id) {
  char key[64];
  snprintf(key, sizeof(key), "%s.visual.glow", id);
  glow_options_apply(g, o, key);
  for (size_t i = 0; i < SWITCHES; i++) {
    snprintf(key, sizeof(key), "%s.visual.%s", id, k_switches[i].name);
    glow_options_apply(g, o, key);
  }
}

bool glow_options_any(const GlowOptions *g) {
  return g->level > 0 || g->world || g->aura || g->trail || g->light || g->scenery || g->depth || g->shadow;
}

float glow_options_strength(const GlowOptions *g) {
  return g->level > 0 ? k_strength[g->level] : g->world || g->aura || g->scenery ? k_strength[2] : 0.0f;
}

bool glow_lit(const GlowOptions *g, int kind) {
  if (kind == GLOW_SHOT || kind == GLOW_CHARGE) return g->level > 0;
  return g->world && (kind == GLOW_ESHOT || kind == GLOW_ITEM || kind == GLOW_FX);
}

bool glow_emits(const GlowOptions *g, int kind) {
  return (g->light || g->shadow) &&
         (kind == GLOW_SHOT || kind == GLOW_CHARGE || kind == GLOW_ESHOT || kind == GLOW_FX);
}

/* --- luzes ------------------------------------------------------------------ */

void glow_sum_color(const GlowSum *a, float *r, float *g, float *b) {
  float cr = (float)(a->sr / a->sw), cg = (float)(a->sg / a->sw), cb = (float)(a->sb / a->sw);
  float mean = (cr + cg + cb) / 3.0f;
  cr = fmaxf(0.0f, mean + (cr - mean) * 1.6f);
  cg = fmaxf(0.0f, mean + (cg - mean) * 1.6f);
  cb = fmaxf(0.0f, mean + (cb - mean) * 1.6f);
  float mx = fmaxf(1e-3f, fmaxf(cr, fmaxf(cg, cb)));
  *r = cr / mx;
  *g = cg / mx;
  *b = cb / mx;
}

int glow_light_slot(const VideoLight *lights, int *n, float power) {
  if (*n < VIDEO_MAX_LIGHTS) return (*n)++;
  int slot = 0;
  for (int k = 1; k < *n; k++)
    if (lights[k].power < lights[slot].power) slot = k;
  return power <= lights[slot].power ? -1 : slot;
}

/* Manchas a cada 0,75 px. A força de cada uma é dividida pela soma das
 * vizinhas, para a linha ter o brilho pedido. */
void glow_trail(const float *px, const float *py, int n, float hx, float hy, float r, float g, float b, float power) {
  const float step = 0.75f, len_frames = 7.0f;
  float ax = hx, ay = hy;
  for (int k = 1; k < n; k++) {
    float bx = px[k], by = py[k];
    float dx = bx - ax, dy = by - ay;
    float len = sqrtf(dx * dx + dy * dy);
    if (len > 70.0f) break;
    if (len >= 0.5f) {
      int spots = (int)(len / step) + 1;
      for (int i = 0; i < spots; i++) {
        float t = (float)i / (float)spots;
        float w0 = 1.0f - ((float)(k - 1) + t) / len_frames;
        if (w0 <= 0) return;
        float rad = 1.6f + 2.2f * w0;
        float inten = powf(w0, 1.5f) * 0.55f * power * step / (rad * 1.772f);
        int a = (int)(inten * 255.0f + 0.5f);
        if (a <= 0) continue;
        if (a > 255) a = 255;
        uint32_t rgba = (uint32_t)(r * 255.0f) << 24 | (uint32_t)(g * 255.0f) << 16 | (uint32_t)(b * 255.0f) << 8 |
                        (uint32_t)a;
        video_glow_spot(ax + dx * t, ay + dy * t, rad, rgba);
      }
    }
    ax = bx;
    ay = by;
  }
}

/* --- sombra ------------------------------------------------------------------- */

/* Luz bloqueada (VideoShadow): só existe onde a luz chegaria, e some com ela.
 *
 * Fontes: as luzes perto umas das outras (os pedaços de uma explosão, um
 * tiro carregado) viram uma fonte só, no centro delas, pesando a força: uma
 * sombra que acompanha o clarão, em vez de uma por pedaço piscando. Valem as
 * quatro mais fortes; as luzes das outras passam por tudo. Raio da fonte
 * (penumbra) pela força e pelo espalhamento do grupo.
 *
 * O principal não projeta abaixo dos próprios pés (o chão em que pisa), e
 * nenhum objeto bloqueia uma fonte que está dentro dele (a explosão sobre o
 * inimigo, a carga no X). A luz bloqueada também escurece o pixel na proporção
 * da que chegaria ali (SHADOW_DARK): sem isso a sombra quase não se via. */
#define SHADOW_DEPTH 0.35f /* D / (D + h): a sombra 1,5 vez maior, centrada na luz */
#define SHADOW_GROUP 40.0f /* luzes até essa distância do grupo entram nele */
#define SHADOW_INSIDE 3    /* fonte até essa distância da caixa de um objeto: ele não a bloqueia */
#define SHADOW_DARK 2.0f   /* luz bloqueada que escurece o desenho (com a luz no cenário) */

void glow_shadow(VideoShadow *sh, const uint8_t *codes, int w, int h, const uint32_t owner[256], VideoLight *lights,
                 const bool *blocked, int n, float floor_y, float scale) {
  sh->depth = SHADOW_DEPTH;
  sh->floor_y = floor_y;
  sh->dark = SHADOW_DARK / scale;
  /* Das mais fortes para as mais fracas: as fortes decidem os grupos. */
  int order[VIDEO_MAX_LIGHTS];
  for (int i = 0; i < n; i++) order[i] = i;
  for (int i = 1; i < n; i++)
    for (int j = i; j > 0 && lights[order[j]].power > lights[order[j - 1]].power; j--) {
      int t = order[j];
      order[j] = order[j - 1];
      order[j - 1] = t;
    }
  float wsum[VIDEO_MAX_SHADOWS] = {0}, sx[VIDEO_MAX_SHADOWS] = {0}, sy[VIDEO_MAX_SHADOWS] = {0};
  float pmax[VIDEO_MAX_SHADOWS] = {0};
  int ns = 0;
  for (int k = 0; k < n; k++) {
    int i = order[k];
    lights[i].shadow = 0;
    if (!blocked[i]) continue;
    int s = 0;
    for (; s < ns; s++) {
      float dx = lights[i].x - sx[s] / wsum[s], dy = lights[i].y - sy[s] / wsum[s];
      if (dx * dx + dy * dy <= SHADOW_GROUP * SHADOW_GROUP) break;
    }
    if (s == ns) {
      if (ns == VIDEO_MAX_SHADOWS) continue;
      ns++;
    }
    float wgt = lights[i].power + 0.01f;
    wsum[s] += wgt;
    sx[s] += lights[i].x * wgt;
    sy[s] += lights[i].y * wgt;
    if (lights[i].power > pmax[s]) pmax[s] = lights[i].power;
    lights[i].shadow = s + 1;
  }
  sh->n = ns;
  for (int s = 0; s < ns; s++) {
    float cx = sx[s] / wsum[s], cy = sy[s] / wsum[s];
    /* Espalhamento: a luz mais longe do centro do grupo. */
    float spread = 0;
    for (int i = 0; i < n; i++) {
      if (lights[i].shadow != s + 1) continue;
      float dx = lights[i].x - cx, dy = lights[i].y - cy;
      spread = fmaxf(spread, sqrtf(dx * dx + dy * dy));
    }
    sh->x[s] = cx;
    sh->y[s] = cy;
    sh->size[s] = fminf(3.0f + 5.0f * pmax[s] + 0.4f * spread, 14.0f);
  }
  if (!ns) return;
  /* Caixa de cada código que projeta; as partes de um objeto contam como um. */
  int bx0[256], by0[256], bx1[256], by1[256];
  for (int c = 0; c < 256; c++) {
    bx0[c] = by0[c] = 1 << 20;
    bx1[c] = by1[c] = -1;
  }
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      uint8_t c = codes[(size_t)y * w + x];
      if (!sh->caster[c]) continue;
      if (x < bx0[c]) bx0[c] = x;
      if (x > bx1[c]) bx1[c] = x;
      if (y < by0[c]) by0[c] = y;
      if (y > by1[c]) by1[c] = y;
    }
  for (int c = 0; c < 256; c++) {
    if (!sh->caster[c] || bx1[c] < 0) continue;
    bool principal = (sh->caster[c] & 3u) == VIDEO_CAST_MAIN;
    int x0 = bx0[c], y0 = by0[c], x1 = bx1[c], y1 = by1[c];
    for (int k = 0; k < 256; k++) {
      if (k == c || !sh->caster[k] || bx1[k] < 0) continue;
      if (!(principal ? (sh->caster[k] & 3u) == VIDEO_CAST_MAIN : owner[k] == owner[c])) continue;
      if (bx0[k] < x0) x0 = bx0[k];
      if (by0[k] < y0) y0 = by0[k];
      if (bx1[k] > x1) x1 = bx1[k];
      if (by1[k] > y1) y1 = by1[k];
    }
    for (int s = 0; s < ns; s++)
      if (sh->x[s] >= x0 - SHADOW_INSIDE && sh->x[s] <= x1 + 1 + SHADOW_INSIDE && sh->y[s] >= y0 - SHADOW_INSIDE &&
          sh->y[s] <= y1 + 1 + SHADOW_INSIDE)
        sh->caster[c] |= (uint8_t)VIDEO_CAST_SKIP(s);
  }
}

/* --- profundidade ---------------------------------------------------------------- */

void glow_haze(GlowHaze *z, const uint32_t *img, const uint8_t *codes, const bool far[256], int w, int h) {
  double r = 0, g = 0, b = 0;
  long n = 0;
  size_t total = (size_t)w * h;
  for (size_t p = 0; p < total; p++) {
    if (!far[codes[p]]) continue;
    uint32_t c = img[p];
    r += c & 0xFF;
    g += (c >> 8) & 0xFF;
    b += (c >> 16) & 0xFF;
    n++;
  }
  if (n * 50 < (long)total) return;
  float m[3] = {(float)(r / n / 255.0), (float)(g / n / 255.0), (float)(b / n / 255.0)};
  for (int i = 0; i < 3; i++) z->c[i] = z->valid ? z->c[i] + (m[i] - z->c[i]) * 0.15f : m[i];
  z->valid = true;
}

/* --- rastro do dash ----------------------------------------------------------------- */

#define STAMPS 16
#define STAMP_MAX 96  /* o X na Ride Armor passa de 64 de altura com o soco */
#define AFTER_STEP 6  /* quadros entre duas imagens do rastro */
#define AFTER_COUNT 3

typedef struct Stamp {
  long tick; /* 0: vaga livre */
  int wx, wy; /* canto no mapa */
  int w, h;
  uint32_t pix[STAMP_MAX * STAMP_MAX]; /* A = 0: transparente */
} Stamp;
struct GlowStamps {
  int next;
  uint32_t *img;
  size_t img_size;
  Stamp at[STAMPS];
};

GlowStamps *glow_stamps_create(void) { return (GlowStamps *)calloc(1, sizeof(GlowStamps)); }

void glow_stamps_clear(GlowStamps *s) {
  for (int i = 0; s && i < STAMPS; i++) s->at[i].tick = 0;
}

void glow_stamps_push(GlowStamps *st, long tick, const GlowSum *box, const uint32_t *img, const uint8_t *codes,
                      const bool is[256], int w, int mx, int my) {
  int sw = box->x1 - box->x0, sh = box->y1 - box->y0;
  if (!st || sw <= 0 || sh <= 0 || sw > STAMP_MAX || sh > STAMP_MAX) return;
  Stamp *s = &st->at[st->next];
  st->next = (st->next + 1) % STAMPS;
  s->tick = tick;
  s->wx = box->x0 + mx;
  s->wy = box->y0 + my;
  s->w = sw;
  s->h = sh;
  for (int y = 0; y < sh; y++)
    for (int x = 0; x < sw; x++) {
      size_t p = (size_t)(box->y0 + y) * w + box->x0 + x;
      s->pix[y * STAMP_MAX + x] = is[codes[p]] ? img[p] | 0xFF000000u : 0;
    }
}

const uint32_t *glow_stamps_draw(GlowStamps *st, long tick, const uint32_t *img, const uint8_t *codes, const bool is[256],
                                 int w, int h, int mx, int my, int left, int right) {
  if (!st) return img;
  /* Do mais velho para o mais novo, para o mais novo ficar por cima. */
  const Stamp *draw[AFTER_COUNT];
  int nd = 0;
  for (int k = AFTER_COUNT; k >= 1; k--) {
    long want = tick - (long)k * AFTER_STEP;
    for (int i = 0; i < STAMPS; i++)
      if (st->at[i].tick && st->at[i].tick == want && nd < AFTER_COUNT) draw[nd++] = &st->at[i];
  }
  if (!nd) return img;
  size_t size = (size_t)w * h * 4;
  if (st->img_size < size) {
    uint32_t *bigger = (uint32_t *)realloc(st->img, size);
    if (!bigger) return img;
    st->img = bigger;
    st->img_size = size;
  }
  memcpy(st->img, img, size);
  for (int d = 0; d < nd; d++) {
    const Stamp *s = draw[d];
    int age = (int)((tick - s->tick) / AFTER_STEP); /* 1 a AFTER_COUNT */
    float a = 0.7f - 0.17f * (float)age;
    int ox = s->wx - mx, oy = s->wy - my;
    for (int y = 0; y < s->h; y++) {
      int ty = oy + y;
      if (ty < 0 || ty >= h) continue;
      for (int x = 0; x < s->w; x++) {
        int tx = ox + x;
        uint32_t sp = s->pix[y * STAMP_MAX + x];
        if (!sp || tx < left || tx >= w - right) continue;
        size_t p = (size_t)ty * w + tx;
        if (is[codes[p]]) continue; /* atrás do personagem de agora */
        /* Cor puxada para o ciano, misturada com o fundo. */
        float sr = (float)(sp & 0xFF) * 0.5f + 0.5f * 90.0f, sg = (float)((sp >> 8) & 0xFF) * 0.5f + 0.5f * 200.0f,
              sb = (float)((sp >> 16) & 0xFF) * 0.5f + 0.5f * 255.0f;
        uint32_t bp = st->img[p];
        float br = (float)(bp & 0xFF), bg = (float)((bp >> 8) & 0xFF), bb = (float)((bp >> 16) & 0xFF);
        uint32_t r = (uint32_t)(br + (sr - br) * a), g = (uint32_t)(bg + (sg - bg) * a),
                 b = (uint32_t)(bb + (sb - bb) * a);
        st->img[p] = r | g << 8 | b << 16 | (bp & 0xFF000000u);
      }
    }
  }
  return st->img;
}

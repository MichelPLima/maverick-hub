/* Ver psx_glow.h. */
#include "psx_glow.h"

#include <math.h>
#include <string.h>

#include "psx_scene.h"

#define IMG_PIXELS ((PSX_SCREEN_W + 2 * PSX_MARGIN_MAX) * PSX_SCREEN_H)
#define MAX_LIGHTS 48

typedef struct Light {
  uint32_t object;
  uint8_t kind;
  float r, g, b, power;
  int npts;
  float px[GLOW_TRAIL_POINTS], py[GLOW_TRAIL_POINTS]; /* [0] = agora, em pixels da imagem */
} Light;

typedef struct Frame {
  bool valid; /* tem mapa */
  int w, h;
  PsxGlowInfo info;
  uint8_t codes[IMG_PIXELS];
  uint8_t mask[IMG_PIXELS];   /* quanto cada pixel brilha */
  uint8_t emit[IMG_PIXELS];   /* quanto o cenário ilumina em volta */
  uint32_t color[IMG_PIXELS]; /* cor no lugar da do jogo (A = 255) */
  bool has_color, has_emit, has_player, depth;
  uint32_t aura; /* cor da aura; 0: sem */
  int floor;     /* os pés do personagem */
  float haze[3];
  int n;
  Light lights[MAX_LIGHTS];
} Frame;

static const PsxGlowGame *s_game;
static GlowOptions s_opt;
static GlowHaze s_haze;
static Frame s_frames[2], s_mid;
static int s_cur;
static long s_tick;
/* Cor da carga e quando foi vista. */
static float s_charge[3];
static long s_charge_tick = -1000;

/* --- opções ------------------------------------------------------------------ */

static void update(void) { video_set_glow_strength(glow_options_strength(&s_opt)); }

void psx_glow_init(const PsxGlowGame *game, const Options *o) {
  s_game = game;
  if (game) glow_options_load(&s_opt, o, game->id);
  psx_glow_reset();
  update();
}
void psx_glow_apply_option(const Options *o, const char *key) {
  if (s_game && glow_options_apply(&s_opt, o, key)) update();
}
void psx_glow_off(void) {
  s_game = NULL;
  s_opt = (GlowOptions){0};
  update();
}
bool psx_glow_enabled(void) { return s_game && glow_options_any(&s_opt); }

void psx_glow_reset(void) {
  s_frames[0].valid = s_frames[1].valid = false;
  s_haze.valid = false;
  s_charge_tick = -1000;
}

/* --- por quadro ---------------------------------------------------------------- */

static const Light *find_light(const Frame *f, uint32_t object) {
  for (int i = 0; f->valid && i < f->n; i++)
    if (f->lights[i].object == object) return &f->lights[i];
  return NULL;
}

/* A máscara do que brilha, as cores da aura e o que o cenário ilumina, pelo
 * mapa de códigos e a imagem. */
static void build_mask(Frame *f, const uint32_t *img) {
  uint8_t lit[256];
  bool scenery[256], any_scenery = false;
  for (int c = 0; c < 256; c++) {
    int kind = f->info.kind[c];
    lit[c] = glow_lit(&s_opt, kind) ? 255 : 0;
    scenery[c] = s_opt.scenery && (f->info.scenery[c].glow || f->info.scenery[c].emit);
    any_scenery |= scenery[c];
  }
  f->has_emit = any_scenery && s_opt.light;
  if (f->has_color) memset(f->color, 0, sizeof(f->color));
  f->has_color = false;
  size_t total = (size_t)f->w * f->h;
  for (size_t i = 0; i < total; i++) {
    uint8_t c = f->codes[i];
    f->mask[i] = lit[c];
    f->emit[i] = 0;
    if (f->aura && f->info.kind[c] == GLOW_PLAYER) {
      f->mask[i] = 255;
      f->color[i] = f->aura;
      f->has_color = true;
    }
    if (!scenery[c]) continue;
    const PsxGlowScenery *s = &f->info.scenery[c];
    uint32_t p = img[i];
    int r = p & 255, g = (p >> 8) & 255, b = (p >> 16) & 255;
    int top = r > g ? r : g, bottom = r < g ? r : g;
    if (b > top) top = b;
    if (b < bottom) bottom = b;
    int k = top - s->low, sat = (top - bottom - s->sat) * 2;
    if (s->sat && sat < k) k = sat;
    k *= 4; /* cheio 64 níveis acima */
    if (k <= 0) continue;
    if (k > 256) k = 256;
    f->mask[i] = (uint8_t)(s->glow * k >> 8);
    f->emit[i] = (uint8_t)(s->emit * k >> 8);
  }
}

static void add_light(Frame *f, const Frame *prev, const GlowSum *sum, uint32_t object, uint8_t kind) {
  if (f->n == MAX_LIGHTS) return;
  Light *l = &f->lights[f->n++];
  l->object = object;
  l->kind = kind;
  glow_sum_color(sum, &l->r, &l->g, &l->b);
  l->power = glow_sum_power(sum);
  l->px[0] = (float)(sum->cx / sum->count);
  l->py[0] = (float)(sum->cy / sum->count);
  l->npts = 1;
  const Light *o = find_light(prev, object);
  if (!o || kind == GLOW_CHARGE || kind == GLOW_FX || fabsf(o->px[0] - l->px[0]) > GLOW_TRAIL_JUMP ||
      fabsf(o->py[0] - l->py[0]) > GLOW_TRAIL_JUMP)
    return;
  for (int i = 0; i < o->npts && l->npts < GLOW_TRAIL_POINTS; i++, l->npts++) {
    l->px[l->npts] = o->px[i];
    l->py[l->npts] = o->py[i];
  }
}

void psx_glow_after_frame(const Psx *p, const uint32_t *img, int w, int h) {
  if (!psx_glow_enabled()) return;
  const Frame *prev = &s_frames[s_cur];
  s_cur ^= 1;
  Frame *f = &s_frames[s_cur];
  s_tick++;
  f->n = 0;
  f->aura = 0;
  f->depth = f->has_player = false;
  f->w = w;
  f->h = h;
  f->valid = (size_t)w * h <= IMG_PIXELS && psx_scene_marks(p, PSX_VIEW_FULL, f->codes);
  if (!f->valid) return;
  s_game->info(p, &f->info);
  if (!f->info.playing) {
    f->valid = false;
    return;
  }

  static GlowSum sum[256];
  for (int c = 0; c < 256; c++)
    if (f->info.kind[c] <= GLOW_PLAYER) glow_sum_init(&sum[c], w, h);
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      size_t i = (size_t)y * w + x;
      uint8_t c = f->codes[i], kind = f->info.kind[c];
      if (kind != GLOW_NONE && kind <= GLOW_PLAYER) glow_sum_add(&sum[c], x, y, img[i]);
    }
  for (int c = 0; c < 256; c++) {
    uint8_t kind = f->info.kind[c];
    if (kind == GLOW_NONE || kind > GLOW_PLAYER || sum[c].count < 2) continue;
    if (kind == GLOW_PLAYER) {
      if (!f->has_player || sum[c].y1 > f->floor) f->floor = sum[c].y1;
      f->has_player = true;
      continue;
    }
    if (kind == GLOW_CHARGE) {
      glow_sum_color(&sum[c], &s_charge[0], &s_charge[1], &s_charge[2]);
      s_charge_tick = s_tick;
    }
    if (glow_lit(&s_opt, kind) || glow_emits(&s_opt, kind)) add_light(f, prev, &sum[c], f->info.object[c], kind);
  }

  /* Aura: enquanto a carga existe, na cor dela (vista há pouco), pulsando. */
  if (s_opt.aura && f->info.charging && s_tick - s_charge_tick <= 8) {
    float k = (0.55f + 0.3f * sinf((float)s_tick * 0.45f)) * 255.0f;
    f->aura = (uint32_t)(s_charge[0] * k) | (uint32_t)(s_charge[1] * k) << 8 | (uint32_t)(s_charge[2] * k) << 16 |
              0xFF000000u;
  }
  if (s_opt.depth) {
    bool far[256];
    for (int c = 0; c < 256; c++) far[c] = f->info.kind[c] == PSX_GLOW_FAR;
    glow_haze(&s_haze, img, f->codes, far, w, h);
    f->depth = s_haze.valid;
    memcpy(f->haze, s_haze.c, sizeof(f->haze));
  }
  build_mask(f, img);
}

/* --- apresentação ------------------------------------------------------------------ */

/* Quanto cada plano recebe de luz, com a luz no cenário e só com a sombra, e
 * quanto recebe de sombra. */
static const float k_light[PSX_GLOW_KINDS] = {
    [GLOW_SHOT] = GLOW_LIGHT_EMITTER, [GLOW_CHARGE] = GLOW_LIGHT_EMITTER, [GLOW_ESHOT] = GLOW_LIGHT_EMITTER,
    [GLOW_ITEM] = GLOW_LIGHT_OBJ,     [GLOW_FX] = GLOW_LIGHT_EMITTER,     [GLOW_PLAYER] = GLOW_LIGHT_OBJ,
    [PSX_GLOW_OBJECT] = GLOW_LIGHT_OBJ, [PSX_GLOW_TERRAIN] = 1.0f, [PSX_GLOW_FAR] = 0.4f, [PSX_GLOW_FRONT] = 0.55f};
static const float k_light_shadow[PSX_GLOW_KINDS] = {[GLOW_ITEM] = GLOW_SHADOW_ONLY_OBJ,
                                                     [GLOW_PLAYER] = GLOW_SHADOW_ONLY_OBJ,
                                                     [PSX_GLOW_OBJECT] = GLOW_SHADOW_ONLY_OBJ,
                                                     [PSX_GLOW_TERRAIN] = 0.55f};

static void present_light(const Frame *f, const uint8_t *codes, const uint8_t *emit, bool middle) {
  static VideoDepth depth;
  static VideoShadow shadow;
  bool shade = s_opt.shadow && f->has_player;
  if (f->depth) {
    for (int c = 0; c < 256; c++) depth.weight[c] = f->info.kind[c] == PSX_GLOW_FAR ? 1.0f : 0.0f;
    memcpy(depth.haze, f->haze, sizeof(depth.haze));
  }
  float weight[256] = {0}, scale = s_opt.light ? 1.0f : GLOW_SHADOW_ONLY_POWER;
  VideoLight lights[VIDEO_MAX_LIGHTS];
  bool blocked[VIDEO_MAX_LIGHTS];
  int n = 0;
  if (s_opt.light || shade) {
    for (int c = 0; c < 256; c++) weight[c] = (s_opt.light ? k_light : k_light_shadow)[f->info.kind[c]];
    for (int i = 0; i < f->n; i++) {
      const Light *l = &f->lights[i];
      if (!glow_emits(&s_opt, l->kind)) continue;
      float x = l->px[0], y = l->py[0];
      if (middle && l->npts >= 2) {
        x = (x + l->px[1]) * 0.5f;
        y = (y + l->py[1]) * 0.5f;
      }
      VideoLight v = glow_light(x, y, l->r, l->g, l->b, l->power, scale);
      int slot = glow_light_slot(lights, &n, v.power);
      if (slot < 0) continue;
      lights[slot] = v;
      blocked[slot] = l->kind != GLOW_CHARGE;
    }
  }
  if (shade) {
    memset(&shadow, 0, sizeof(shadow));
    for (int c = 0; c < 256; c++) {
      int kind = f->info.kind[c];
      if (kind == PSX_GLOW_TERRAIN) shadow.receiver[c] = 1.0f;
      if (kind == GLOW_PLAYER) shadow.caster[c] = VIDEO_CAST_MAIN;
      if (kind == PSX_GLOW_OBJECT || kind == GLOW_ITEM) shadow.caster[c] = VIDEO_CAST_OTHER;
    }
    glow_shadow(&shadow, codes, f->w, f->h, f->info.object, lights, blocked, n, (float)f->floor, scale);
  }
  if (n || emit || f->depth)
    video_upload_light(codes, f->w, f->h, f->w, weight, lights, n, emit, 1.0f, f->depth ? &depth : NULL,
                       shade ? &shadow : NULL);
}

void psx_glow_present(const Psx *p, PsxGlowWhich which, int w, int h) {
  if (!psx_glow_enabled()) return;
  const Frame *f = &s_frames[which == PSX_GLOW_PREVIOUS ? s_cur ^ 1 : s_cur];
  if (!f->valid || f->w != w || f->h != h) return;
  const Frame *img = f; /* de onde vêm os mapas */
  if (which == PSX_GLOW_MIDDLE) {
    if (!psx_scene_marks(p, PSX_VIEW_MID, s_mid.codes)) return;
    int mw, mh;
    const uint32_t *pixels = video_game_pixels(&mw, &mh);
    s_mid.w = w;
    s_mid.h = h;
    s_mid.info = f->info;
    s_mid.aura = f->aura;
    build_mask(&s_mid, pixels);
    img = &s_mid;
  }
  if (s_opt.light || s_opt.depth || s_opt.shadow)
    present_light(f, img->codes, img->has_emit ? img->emit : NULL, which == PSX_GLOW_MIDDLE);
  if (glow_options_strength(&s_opt) <= 0) return;
  video_upload_glow(img->mask, w, h, w);
  if (img->has_color) video_upload_glow_color(img->color, w, h, w);
  for (int i = 0; i < f->n; i++) {
    const Light *l = &f->lights[i];
    if (l->npts < 2 || !glow_lit(&s_opt, l->kind)) continue;
    float x = l->px[0], y = l->py[0];
    if (which == PSX_GLOW_MIDDLE) {
      x = (x + l->px[1]) * 0.5f;
      y = (y + l->py[1]) * 0.5f;
    }
    glow_trail(l->px, l->py, l->npts, x, y, l->r, l->g, l->b, l->power);
  }
}

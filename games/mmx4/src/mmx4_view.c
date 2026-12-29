/* Ver mmx4_view.h. */
#include "mmx4_view.h"

#include "mmx4_glow.h"
#include "mmx4_ram.h"
#include "psx_scene.h"

/* As primitivas saem de quatro reservas por tela: objetos, quadrados do
 * cenário, peças do HUD e barras de energia. Cada rotina de desenho anota onde começa a
 * escrever; o dono de uma primitiva é a última anotação antes dela. */
enum { POOL_OBJ, POOL_TILE, POOL_HUD, POOL_GAUGE, POOLS };
enum { OWNER_OBJ, OWNER_LAYER, OWNER_HUD_LEFT, OWNER_HUD_RIGHT };

typedef struct Owner {
  uint32_t start; /* primeira primitiva */
  uint32_t key;   /* objeto (endereço e tipo) ou camada */
  uint8_t kind;
  int16_t x, y;   /* posição do objeto na tela, ou rolagem da camada */
  int16_t mx, my; /* para voltar meio quadro */
  uint8_t mark;   /* código do objeto no mapa */
} Owner;

#define OWNERS_MAX 512
typedef struct Pool {
  int n;
  Owner at[OWNERS_MAX];
} Pool;

typedef struct Layer {
  bool drawn;
  int16_t x, y;
  int8_t slot[2];     /* lugar na lista de ordenação: na frente e atrás */
  bool margin[2];     /* margem já desenhada */
  int16_t mx, my;
} Layer;

typedef struct Frame {
  bool taken; /* a lista já foi para a GPU: a próxima anotação começa outra */
  Pool pool[POOLS];
  Layer layer[3];
  int bar_l, bar_r;
} Frame;

static Frame s_frame[2];
static int s_margin;
static bool s_mid, s_marks, s_hud_edge = true, s_bars = true;
static int s_front; /* os quadrados que estão sendo desenhados ficam na frente dos objetos */

#define JUMP 32 /* acima disto não é movimento: trocou de lugar */

/* --- anotações durante a montagem do quadro --------------------------------- */

static Frame *building(const Psx *p) {
  Frame *f = &s_frame[x4_u8(p, X4_SP_BUFFER) & 1];
  if (f->taken) {
    f->taken = false;
    for (int i = 0; i < POOLS; i++) f->pool[i].n = 0;
    memset(f->layer, 0, sizeof(f->layer));
  }
  return f;
}

static void note(const Psx *p, int pool, uint32_t cursor, uint8_t kind, uint32_t key, int x, int y) {
  Pool *q = &building(p)->pool[pool];
  uint32_t start = x4_u32(p, cursor) & 0x1FFFFFu;
  while (q->n && q->at[q->n - 1].start >= start) q->n--; /* a anterior não desenhou nada, ou a reserva recomeçou */
  if (q->n == OWNERS_MAX) return;
  Owner *o = &q->at[q->n++];
  o->start = start;
  o->kind = kind;
  o->key = key;
  o->x = (int16_t)x;
  o->y = (int16_t)y;
  o->mx = o->my = 0;
}

static bool watching(const Psx *p) { return p->host.scene != NULL; }

static int layer_x(const Psx *p, int i) { return x4_s16(p, X4_LAYERS + (uint32_t)i * X4_LAYER_SIZE + 0xA); }
static int layer_y(const Psx *p, int i) { return x4_s16(p, X4_LAYERS + (uint32_t)i * X4_LAYER_SIZE + 0xE); }

static void note_object(const Psx *p) {
  uint32_t obj = p->r[4];
  int x = x4_s16(p, obj + 0xA), y = x4_s16(p, obj + 0xE), bg = (int8_t)x4_u8(p, obj + 0x14);
  if (bg >= 0 && bg < 3) {
    x -= layer_x(p, bg);
    y -= layer_y(p, bg);
  }
  note(p, POOL_OBJ, X4_SP_OBJ_CURSOR, OWNER_OBJ, obj << 8 | x4_u8(p, obj + 1), x, y);
}

static void note_layer(const Psx *p, bool stage) {
  uint32_t i = p->r[4];
  if (i > 2) return;
  int x = layer_x(p, (int)i), y = layer_y(p, (int)i);
  note(p, POOL_TILE, X4_SP_TILE_CURSOR, OWNER_LAYER, i, x, y);
  if (!stage) return;
  Layer *l = &building(p)->layer[i];
  l->drawn = true;
  l->x = (int16_t)x;
  l->y = (int16_t)y;
  l->slot[0] = (int8_t)x4_u8(p, X4_LAYERS + i * X4_LAYER_SIZE + 0x4A);
  l->slot[1] = (int8_t)x4_u8(p, X4_LAYERS + i * X4_LAYER_SIZE + 0x4B);
}

static PsxBlockFn s_sprite, s_quad_flat, s_quad_shaded, s_armor, s_tiles, s_blocks, s_hud_piece, s_hud_gauge;

static void on_sprite(Psx *p) {
  if (watching(p)) note_object(p);
  x4_original(p, s_sprite);
}
static void on_quad_flat(Psx *p) {
  if (watching(p)) note_object(p);
  x4_original(p, s_quad_flat);
}
static void on_quad_shaded(Psx *p) {
  if (watching(p)) note_object(p);
  x4_original(p, s_quad_shaded);
}
static void on_armor(Psx *p) {
  if (watching(p)) note_object(p);
  x4_original(p, s_armor);
}
static void on_tiles(Psx *p) {
  if (watching(p)) note_layer(p, true);
  x4_original(p, s_tiles);
}
static void on_blocks(Psx *p) {
  if (watching(p)) note_layer(p, false);
  x4_original(p, s_blocks);
}
/* Peça do HUD: a0 = lugar (7: retrato do chefe, à direita). */
static void on_hud_piece(Psx *p) {
  if (watching(p)) note(p, POOL_HUD, X4_SP_TILE_CURSOR, p->r[4] == 7 ? OWNER_HUD_RIGHT : OWNER_HUD_LEFT, 0, 0, 0);
  x4_original(p, s_hud_piece);
}
/* Barra de energia: a0 = x. */
static void on_hud_gauge(Psx *p) {
  if (watching(p))
    note(p, POOL_GAUGE, X4_SP_GAUGE_CURSOR, (int32_t)p->r[4] > PSX_SCREEN_W / 2 ? OWNER_HUD_RIGHT : OWNER_HUD_LEFT, 0, 0, 0);
  x4_original(p, s_hud_gauge);
}

void mmx4_view_install(PsxBlockFn *table) {
  x4_hook(table, 0x80024334, on_sprite, &s_sprite);
  x4_hook(table, 0x80024920, on_quad_flat, &s_quad_flat);
  x4_hook(table, 0x80024B9C, on_quad_shaded, &s_quad_shaded);
  x4_hook(table, 0x8002588C, on_armor, &s_armor);
  x4_hook(table, 0x80026AA0, on_tiles, &s_tiles);
  x4_hook(table, 0x80026CEC, on_blocks, &s_blocks);
  x4_hook(table, 0x80025188, on_hud_piece, &s_hud_piece);
  x4_hook(table, 0x80025588, on_hud_gauge, &s_hud_gauge);
}

/* --- movimento entre os dois quadros --------------------------------------------- */

static int half(int d) { return d > JUMP || d < -JUMP ? 0 : d >> 1; }

/* Quanto a camada andou. Algumas fases rolam sem fim, dando a volta numa faixa
 * de blocos: a volta não é movimento. */
static int layer_dx(const Psx *p, uint32_t i, int d) {
  uint32_t a = X4_LAYERS + i * X4_LAYER_SIZE;
  int loop = (x4_u8(p, a + 0x4E) - x4_u8(p, a + 0x4D) + 1) * 256;
  if (loop > 0 && (d > JUMP || d < -JUMP)) d += d > 0 ? -loop : loop;
  return d;
}

static void find_motion(const Psx *p, Frame *now, const Frame *before) {
  const Pool *old = &before->pool[POOL_OBJ];
  Pool *q = &now->pool[POOL_OBJ];
  for (int i = 0; i < q->n; i++) {
    Owner *o = &q->at[i];
    /* Os objetos são desenhados sempre na mesma ordem: o par costuma estar
     * perto do mesmo lugar da lista. */
    for (int k = 0; k < old->n; k++) {
      const Owner *w = &old->at[(i + k) % old->n];
      if (w->key != o->key) continue;
      o->mx = (int16_t)half(w->x - o->x);
      o->my = (int16_t)half(w->y - o->y);
      break;
    }
  }
  old = &before->pool[POOL_TILE];
  q = &now->pool[POOL_TILE];
  for (int i = 0; i < q->n; i++) {
    Owner *o = &q->at[i];
    if (o->kind != OWNER_LAYER || o->key > 2) continue;
    for (int k = 0; k < old->n; k++) {
      const Owner *w = &old->at[k];
      if (w->kind != OWNER_LAYER || w->key != o->key) continue;
      o->mx = (int16_t)half(layer_dx(p, o->key, o->x - w->x));
      o->my = (int16_t)half(o->y - w->y);
      break;
    }
    now->layer[o->key].mx = o->mx;
    now->layer[o->key].my = o->my;
  }
}

/* --- cenário fora da tela original ------------------------------------------------- */

/* O quadrado (tx, ty) da camada, lido do mapa da fase como o jogo faz ao
 * rolar, com a mesma volta na faixa de blocos. */
static uint16_t tile_at(const Psx *p, uint32_t layer, int tx, int ty) {
  uint32_t a = X4_LAYERS + layer * X4_LAYER_SIZE;
  int bx = tx >> 4, by = ty >> 4, first = x4_u8(p, a + 0x4D), last = x4_u8(p, a + 0x4E);
  int w = x4_u8(p, X4_LAYOUT_WIDTH), h = x4_u8(p, X4_LAYOUT_HEIGHT);
  if (last >= first) {
    if (bx < first) bx += last - first + 1;
    if (bx > last) bx -= last - first + 1;
  }
  if (bx < 0 || by < 0 || bx >= w || by >= h) return 0;
  uint32_t map = x4_u32(p, X4_SP_TILEMAP) + layer * x4_u16(p, X4_LAYOUT_SIZE);
  uint32_t block = x4_u8(p, map + (uint32_t)(by * w + bx));
  return x4_u16(p, x4_u32(p, X4_SP_TILE_PIXELS) + (block * 256 + (uint32_t)((ty & 15) * 16 + (tx & 15))) * 2);
}

/* Alguma camada tem cenário na coluna x da tela? */
static bool column_filled(const Psx *p, const Frame *f, int x) {
  for (uint32_t i = 0; i < 3; i++) {
    const Layer *l = &f->layer[i];
    if (!l->drawn) continue;
    for (int r = 0; r <= 15; r++)
      if (tile_at(p, i, (l->x + x) >> 4, (l->y >> 4) + r)) return true;
  }
  return false;
}

/* Colunas pretas nas beiras: onde o mapa acaba e, com a opção, o que passa
 * dos limites da câmera, que o original nunca mostra (outra sala, sobras). */
static void find_bars(const Psx *p, Frame *f) {
  int e = s_margin, left = 0, right = 0;
  while (left < e && !column_filled(p, f, left - e)) left++;
  while (right < e && !column_filled(p, f, PSX_SCREEN_W - 1 + e - right)) right++;
  int cam = f->layer[0].x, lo = x4_s16(p, X4_LAYERS + 0x1E), hi = x4_s16(p, X4_LAYERS + 0x1C);
  /* Câmera presa num trecho curto (chefes) ou fora dos limites (fases que
   * andam sozinhas): o cenário continua dos lados. */
  if (s_bars && f->layer[0].drawn && cam >= lo && cam <= hi && hi - lo > 64 && !x4_u8(p, X4_BOSS_ON)) {
    if (e - (cam - lo) > left) left = e - (cam - lo);
    if (e - (hi - cam) > right) right = e - (hi - cam);
  }
  /* A torre da Bio Laboratory é uma figura da largura da tela original, girando
   * no lugar: o chão que o jogo usa por baixo não aparece. */
  if (x4_u8(p, X4_STAGE) == 3 && x4_s16(p, X4_LAYERS + 0x20) == 512 && x4_s16(p, X4_LAYERS + 0x22) == 0) left = right = e;
  f->bar_l = left;
  f->bar_r = right;
}

/* --- ganchos da imagem ------------------------------------------------------------- */

static void scene_begin(Psx *p, int buf, PsxSceneFrame *out) {
  Frame *f = &s_frame[buf];
  if (f->taken) { /* nada foi anotado desde a última vez: tela sem cenário nem objetos */
    for (int i = 0; i < POOLS; i++) f->pool[i].n = 0;
    memset(f->layer, 0, sizeof(f->layer));
  }
  f->taken = true;
  if (s_mid) find_motion(p, f, &s_frame[buf ^ 1]);
  if (s_marks) {
    mmx4_glow_begin(p, buf);
    Pool *q = &f->pool[POOL_OBJ];
    for (int i = 0; i < q->n; i++) q->at[i].mark = mmx4_glow_object(p, buf, q->at[i].key);
  }
  bool stage = f->layer[0].drawn || f->layer[1].drawn || f->layer[2].drawn;
  out->wide = s_margin > 0 && stage && x4_u8(p, X4_ENGINE) == 6;
  f->bar_l = f->bar_r = 0;
  if (out->wide) find_bars(p, f);
}

static const Owner *owner_of(const Frame *f, uint32_t addr) {
  static const uint32_t k_size[POOLS] = {1000 * 0x28, 1024 * 16, 0x200, 0x78};
  for (int i = 0; i < POOLS; i++) {
    const Pool *q = &f->pool[i];
    if (!q->n || addr < q->at[0].start || addr - q->at[0].start >= k_size[i]) continue;
    int lo = 0, hi = q->n - 1;
    while (lo < hi) {
      int m = (lo + hi + 1) / 2;
      if (q->at[m].start <= addr) lo = m;
      else hi = m - 1;
    }
    return &q->at[lo];
  }
  return NULL;
}

static void scene_prim(Psx *p, int buf, uint32_t addr, PsxPrimMove *m) {
  if (!addr) return;
  const Owner *o = owner_of(&s_frame[buf], addr);
  if (!o) return;
  m->mid_x = o->mx;
  m->mid_y = o->my;
  if (s_marks && o->kind == OWNER_OBJ) m->mark = o->mark;
  if (s_marks && o->kind == OWNER_LAYER && o->key < 3) m->mark = mmx4_glow_tile(buf, o->key, s_front, x4_u16(p, addr + 14));
  if (!s_hud_edge) return;
  if (o->kind == OWNER_HUD_LEFT) m->x = -s_margin;
  if (o->kind == OWNER_HUD_RIGHT) m->x = s_margin;
}

/* O jogo desenha 21 x 16 quadrados a partir do canto da tela. Desenha os que
 * faltam para cobrir as margens e o deslocamento do quadro do meio. */
static void draw_margins(Psx *p, int buf, Layer *l, uint32_t layer, int list, int view, bool wide) {
  int e = wide ? s_margin : 0;
  int mx = view == PSX_VIEW_MID ? l->mx : 0, my = view == PSX_VIEW_MID ? l->my : 0;
  if (!e && !mx && !my) return;
  uint32_t attrs = x4_u32(p, X4_SP_TILE_ATTRS);
  int cx = l->x >> 4, cy = l->y >> 4, fx = l->x & 15, fy = l->y & 15;
  int c0 = (fx - e - mx) >> 4, c1 = (fx + PSX_SCREEN_W + e - mx + 15) >> 4;
  int r0 = (fy - my) >> 4, r1 = (fy + PSX_SCREEN_H - my + 15) >> 4;
  for (int r = r0; r < r1; r++)
    for (int c = c0; c < c1; c++) {
      if (c >= 0 && c < 21 && r >= 0 && r < 16) {
        c = 20;
        continue;
      }
      uint16_t t = tile_at(p, layer, cx + c, cy + r);
      if (!t || (t >> 15) != list) continue;
      uint32_t at = x4_u32(p, attrs + (t & 0x3FFFu) * 4u);
      uint32_t clut = ((at & 0xF000u) >> 6) + 0x7900u + ((at & 0xF00u) >> 8);
      uint32_t uv = ((at & 0xF0000u) >> 12) | ((at & 0xF00000u) >> 8);
      uint32_t mode = x4_u32(p, X4_TILE_MODES + (uint32_t)(list ? layer + 3 : layer) * 64u + ((at >> 24) & 7u) * 8u + 4);
      psx_scene_sprite(p, view, c * 16 - fx + mx, r * 16 - fy + my, 16, uv | clut << 16, mode, (t & 0x4000u) != 0,
                       s_marks ? mmx4_glow_tile(buf, layer, list, (uint16_t)clut) : 0);
    }
}

static void margins(Psx *p, int buf, uint32_t layer, int list) {
  Layer *l = &s_frame[buf].layer[layer];
  if (!l->drawn || l->margin[list]) return;
  l->margin[list] = true;
  bool wide = psx_scene_wide(p);
  if (wide) draw_margins(p, buf, l, layer, list, PSX_VIEW_FULL, true);
  if (s_mid) draw_margins(p, buf, l, layer, list, PSX_VIEW_MID, wide);
}

#define HUD_SLOT 3 /* na lista de ordenação: depois de todo o cenário e dos objetos */

/* As margens de cada camada entram na lista junto com ela: antes do primeiro
 * grupo de quadrados que o jogo pôs, ou no lugar dela na lista de ordenação
 * quando a tela original não mostra nenhum. */
static void scene_node(Psx *p, int buf, uint32_t addr) {
  uint32_t modes = (X4_TILE_MODES & 0x1FFFFFu) + (uint32_t)buf * 0x180u;
  if (addr - modes < 0x180u) {
    uint32_t list = (addr - modes) / 64u;
    s_front = list >= 3;
    margins(p, buf, list % 3, list >= 3);
    return;
  }
  uint32_t order = (x4_u32(p, X4_DRAW_INFO) & 0x1FFFFFu) + 0x70u;
  if (addr - order >= 48u) return;
  int slot = (int)((addr - order) / 4u);
  if (slot == HUD_SLOT) psx_scene_bars(p, s_frame[buf].bar_l, s_frame[buf].bar_r);
  for (uint32_t i = 0; i < 3; i++)
    for (int list = 0; list < 2; list++) {
      const Layer *l = &s_frame[buf].layer[i];
      if (!l->drawn || l->slot[list] != slot || l->margin[list]) continue;
      bool any = false;
      for (uint32_t b = 0; b < 8 && !any; b++)
        any = x4_u32(p, X4_TILE_HEADS + (uint32_t)buf * 0xC0u + (i + (list ? 3u : 0u)) * 32u + b * 4u) != 0;
      if (!any) margins(p, buf, i, list);
    }
}

static const PsxSceneHooks k_hooks = {scene_begin, scene_node, scene_prim};

/* --- opções -------------------------------------------------------------------------- */

void mmx4_view_set(Psx *p, int margin, bool mid, bool marks) {
  s_margin = margin > PSX_MARGIN_MAX ? PSX_MARGIN_MAX : margin < 0 ? 0 : margin;
  s_mid = mid;
  s_marks = marks;
  psx_scene_config(p, s_margin, mid, marks, &k_hooks);
}
void mmx4_view_set_hud_edge(bool edge) { s_hud_edge = edge; }
void mmx4_view_set_bars(bool bars) { s_bars = bars; }

size_t mmx4_view_side_size(void) { return sizeof(s_frame); }
void mmx4_view_side_save(uint8_t *side) { memcpy(side, s_frame, sizeof(s_frame)); }
void mmx4_view_after_load(Psx *p, const uint8_t *side) {
  if (side) memcpy(s_frame, side, sizeof(s_frame));
  else memset(s_frame, 0, sizeof(s_frame));
  /* de um arquivo: os contadores são índices */
  for (int b = 0; b < 2; b++)
    for (int i = 0; i < POOLS; i++)
      if (s_frame[b].pool[i].n < 0 || s_frame[b].pool[i].n > OWNERS_MAX) memset(&s_frame[b], 0, sizeof(s_frame[b]));
  psx_scene_reset(p);
}

void mmx4_view_check(const Psx *p, long *tiles, long *wrong) {
  if (x4_u8(p, X4_ENGINE) != 6) return;
  for (uint32_t i = 0; i < 3; i++) {
    uint32_t a = X4_LAYERS + i * X4_LAYER_SIZE;
    if (!x4_u8(p, a + 3)) continue;
    int cx = layer_x(p, (int)i) >> 4, cy = layer_y(p, (int)i) >> 4;
    for (int r = 0; r < 16; r++)
      for (int c = 0; c < 21; c++) {
        uint16_t have = x4_u16(p, X4_TILE_CACHE + (i * 1024u + (uint32_t)(((cy + r) & 31) * 32 + ((cx + c) & 31))) * 2u);
        ++*tiles;
        if (have != tile_at(p, i, cx + c, cy + r)) ++*wrong;
      }
  }
}

/* Ver xps_view.h. */
#include "xps_view.h"

#include <stdlib.h>

#include "psx_scene.h"
#include "xps_glow.h"

/* As primitivas saem de quatro reservas por tela: objetos, quadrados do
 * cenário, peças do HUD e barras de energia. Cada rotina de desenho anota onde
 * começa a escrever; o dono de uma primitiva é a última anotação antes dela. */
enum { OWNER_OBJ, OWNER_LAYER, OWNER_HUD_LEFT, OWNER_HUD_RIGHT, OWNER_TEXT };

typedef struct Owner {
  uint32_t start; /* primeira primitiva */
  uint32_t key;   /* objeto (endereço e tipo) ou camada */
  uint8_t kind;
  int16_t x, y;   /* posição do objeto na tela, ou rolagem da camada */
  int16_t mx, my; /* para voltar meio quadro, em meios pixels */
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
  Pool pool[XPS_POOLS];
  Layer layer[3];
  int bar_l, bar_r;
} Frame;

static const XpsGame *s_game;
static Frame s_frame[2];
static int s_margin;
static bool s_mid, s_marks, s_hud_edge = true, s_bars = true;
static int s_front; /* os quadrados que estão sendo desenhados ficam na frente dos objetos */

#define JUMP 32 /* acima disto não é movimento: trocou de lugar */

/* --- anotações durante a montagem do quadro --------------------------------- */

static Frame *building(const Psx *p) {
  Frame *f = &s_frame[xps_u8(p, XPS_SP_BUFFER) & 1];
  if (f->taken) {
    f->taken = false;
    for (int i = 0; i < XPS_POOLS; i++) f->pool[i].n = 0;
    memset(f->layer, 0, sizeof(f->layer));
  }
  return f;
}

/* De que reserva é um endereço (sem os bits altos), na tela buf; XPS_POOLS:
 * de nenhuma. Quem decide é o endereço, e não a rotina: o mod Tweaks do X5
 * desenha barras na reserva das peças do HUD. */
static int pool_of(int buf, uint32_t addr) {
  int i = 0;
  for (; i < XPS_POOLS; i++) {
    const XpsPool *q = &s_game->pool[i];
    if (addr - ((q->base & 0x1FFFFFu) + (uint32_t)buf * q->step) < q->size) break;
  }
  return i;
}

static void note(const Psx *p, uint32_t cursor, uint8_t kind, uint32_t key, int x, int y) {
  uint32_t start = xps_u32(p, cursor) & 0x1FFFFFu;
  int pool = pool_of(xps_u8(p, XPS_SP_BUFFER) & 1, start);
  if (pool == XPS_POOLS) return;
  Pool *q = &building(p)->pool[pool];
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

static uint32_t layer_at(uint32_t i) { return s_game->layers + i * XPS_LAYER_SIZE; }

/* A camada a que esta está presa; negativo: nenhuma. */
static int layer_parent(const Psx *p, uint32_t i) {
  int parent = s_game->tiles_v2 ? xps_s8(p, layer_at(i) + 0x52) : -1;
  return parent > 2 ? -1 : parent;
}

/* Rolagem com que os quadrados da camada são desenhados. */
static void layer_scroll(const Psx *p, uint32_t i, int *x, int *y) {
  uint32_t a = layer_at(i);
  *x = xps_s16(p, a + 0xA);
  *y = xps_s16(p, a + 0xE);
  int parent = layer_parent(p, i);
  if (parent < 0) return;
  *x += xps_s16(p, layer_at((uint32_t)parent) + 0xA);
  *y += xps_s16(p, layer_at((uint32_t)parent) + 0xE);
}
/* O mod Tweaks do X5 põe quadrados marcados da camada 0 na lista da frente da
 * camada 2, em fases que não usam essa camada. */
static bool front_tiles(const Psx *p) { return s_game->front_tiles && s_game->front_tiles(p); }

static void note_object(const Psx *p) {
  uint32_t obj = p->r[4];
  int x = xps_s16(p, obj + 0xA), y = xps_s16(p, obj + 0xE), bg = xps_s8(p, obj + 0x14);
  if (bg >= 0 && bg < 3) {
    x -= xps_s16(p, layer_at((uint32_t)bg) + 0xA);
    y -= xps_s16(p, layer_at((uint32_t)bg) + 0xE);
  }
  note(p, XPS_SP_OBJ_CURSOR, OWNER_OBJ, obj << 8 | xps_u8(p, obj + 1), x, y);
}

static void note_layer(const Psx *p, bool stage) {
  uint32_t i = p->r[4];
  if (i > 2) return;
  int x, y;
  layer_scroll(p, i, &x, &y);
  note(p, XPS_SP_TILE_CURSOR, OWNER_LAYER, i, x, y);
  if (!stage) return;
  Frame *f = building(p);
  Layer *l = &f->layer[i];
  l->drawn = true;
  l->x = (int16_t)x;
  l->y = (int16_t)y;
  l->slot[0] = xps_s8(p, layer_at(i) + 0x4A);
  l->slot[1] = xps_s8(p, layer_at(i) + 0x4B);
  if (i == 0 && front_tiles(p)) f->layer[2].slot[1] = xps_s8(p, layer_at(2) + 0x4B);
}

/* Um gancho para cada rotina de desenho, porque cada um guarda a original. */
#define OBJECT_HOOK(i)                  \
  static void on_object##i(Psx *p) {    \
    if (watching(p)) note_object(p);    \
    xps_original(p, s_object[i]);       \
  }
/* Letras e quadros de diálogo saem da reserva dos objetos sem ser de nenhum. */
#define TEXT_HOOK(i)                                                          \
  static void on_text##i(Psx *p) {                                            \
    if (watching(p)) note(p, XPS_SP_OBJ_CURSOR, OWNER_TEXT, 0, 0, 0);         \
    xps_original(p, s_text[i]);                                               \
  }

static PsxBlockFn s_object[XPS_DRAWS], s_text[XPS_TEXTS], s_tiles, s_blocks, s_hud_piece, s_hud_gauge;

OBJECT_HOOK(0)
OBJECT_HOOK(1)
OBJECT_HOOK(2)
OBJECT_HOOK(3)
TEXT_HOOK(0)
TEXT_HOOK(1)
TEXT_HOOK(2)
TEXT_HOOK(3)
TEXT_HOOK(4)
TEXT_HOOK(5)

static void on_tiles(Psx *p) {
  if (watching(p)) note_layer(p, true);
  xps_original(p, s_tiles);
}
static void on_blocks(Psx *p) {
  if (watching(p)) note_layer(p, false);
  xps_original(p, s_blocks);
}
static void on_hud_piece(Psx *p) {
  if (watching(p))
    note(p, XPS_SP_TILE_CURSOR, s_game->hud_piece_right(p, p->r[4]) ? OWNER_HUD_RIGHT : OWNER_HUD_LEFT, 0, 0, 0);
  xps_original(p, s_hud_piece);
}
static void on_hud_gauge(Psx *p) {
  if (watching(p))
    note(p, XPS_SP_GAUGE_CURSOR, (int16_t)p->r[4] > PSX_SCREEN_W / 2 ? OWNER_HUD_RIGHT : OWNER_HUD_LEFT, 0, 0, 0);
  xps_original(p, s_hud_gauge);
}

static void hook(PsxBlockFn *table, uint32_t addr, PsxBlockFn fn, PsxBlockFn *orig) {
  if (addr) xps_hook(table, addr, fn, orig);
}

void xps_view_install(PsxBlockFn *table, const XpsGame *game) {
  static const PsxBlockFn k_object[XPS_DRAWS] = {on_object0, on_object1, on_object2, on_object3};
  static const PsxBlockFn k_text[XPS_TEXTS] = {on_text0, on_text1, on_text2, on_text3, on_text4, on_text5};
  s_game = game;
  xps_glow_set(game->glow);
  for (int i = 0; i < XPS_DRAWS; i++) hook(table, game->draw_object[i], k_object[i], &s_object[i]);
  for (int i = 0; i < XPS_TEXTS; i++) hook(table, game->draw_text[i], k_text[i], &s_text[i]);
  hook(table, game->draw_tiles, on_tiles, &s_tiles);
  hook(table, game->draw_blocks, on_blocks, &s_blocks);
  hook(table, game->draw_hud_piece, on_hud_piece, &s_hud_piece);
  hook(table, game->draw_hud_gauge, on_hud_gauge, &s_hud_gauge);
}

/* --- movimento entre os dois quadros --------------------------------------------- */

/* Meio quadro de um movimento de d pixels: d meios pixels. */
static int half(int d) {
  static int whole = -1; /* testes: MMX_HALF_OFF deixa o quadro do meio em pixels inteiros */
  if (whole < 0) whole = getenv("MMX_HALF_OFF") != NULL;
  if (d > JUMP || d < -JUMP) return 0;
  return whole ? d & ~1 : d;
}

/* Quanto a camada andou. Algumas fases rolam sem fim, dando a volta numa faixa
 * de blocos: a volta não é movimento. */
static int layer_dx(const Psx *p, uint32_t i, int d) {
  uint32_t a = layer_at(i);
  int loop = (xps_u8(p, a + 0x4E) - xps_u8(p, a + 0x4D) + 1) * 256;
  if (loop > 0 && (d > JUMP || d < -JUMP)) d += d > 0 ? -loop : loop;
  return d;
}

static void find_motion(const Psx *p, Frame *now, const Frame *before) {
  const Pool *old = &before->pool[XPS_POOL_OBJ];
  Pool *q = &now->pool[XPS_POOL_OBJ];
  for (int i = 0; i < q->n; i++) {
    Owner *o = &q->at[i];
    if (o->kind != OWNER_OBJ) continue;
    /* Os objetos são desenhados sempre na mesma ordem: o par costuma estar
     * perto do mesmo lugar da lista. */
    for (int k = 0; k < old->n; k++) {
      const Owner *w = &old->at[(i + k) % old->n];
      if (w->kind != OWNER_OBJ || w->key != o->key) continue;
      o->mx = (int16_t)half(w->x - o->x);
      o->my = (int16_t)half(w->y - o->y);
      break;
    }
  }
  old = &before->pool[XPS_POOL_TILE];
  q = &now->pool[XPS_POOL_TILE];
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

/* As direções em que alguma coisa do quadro para em meio pixel. */
static int find_halves(const Frame *f) {
  int x = 0, y = 0;
  for (int k = 0; k < 2; k++) {
    const Pool *q = &f->pool[k ? XPS_POOL_TILE : XPS_POOL_OBJ];
    for (int i = 0; i < q->n; i++) {
      x |= q->at[i].mx;
      y |= q->at[i].my;
    }
  }
  return (x & 1 ? PSX_HALF_X : 0) | (y & 1 ? PSX_HALF_Y : 0);
}

/* --- cenário fora da tela original ------------------------------------------------- */

/* O quadrado (tx, ty) da camada, lido do mapa da fase como o jogo faz ao
 * rolar, com a mesma volta na faixa de blocos, que não vale numa camada presa
 * a outra. */
static uint16_t tile_at(const Psx *p, uint32_t layer, int tx, int ty) {
  uint32_t a = layer_at(layer);
  int bx = tx >> 4, by = ty >> 4, first = xps_u8(p, a + 0x4D), last = xps_u8(p, a + 0x4E);
  int w = xps_u8(p, s_game->map_width), h = xps_u8(p, s_game->map_height);
  if (last >= first && layer_parent(p, layer) < 0) {
    if (bx < first) bx += last - first + 1;
    if (bx > last) bx -= last - first + 1;
  }
  if (bx < 0 || by < 0 || bx >= w || by >= h) return 0;
  uint32_t map = xps_u32(p, XPS_SP_TILEMAP) + layer * xps_u16(p, s_game->map_size);
  uint32_t block = xps_u8(p, map + (uint32_t)(by * w + bx));
  return xps_u16(p, xps_u32(p, XPS_SP_TILE_PIXELS) + (block * 256 + (uint32_t)((ty & 15) * 16 + (tx & 15))) * 2);
}

/* Página, paleta e lugar do desenho na página. */
static uint32_t tile_attr(const Psx *p, uint16_t tile) {
  return xps_u32(p, xps_u32(p, XPS_SP_TILE_ATTRS) + (tile & 0x3FFFu) * 4u);
}
static bool tile_drawn(const Psx *p, uint16_t tile) {
  return tile && (!s_game->tiles_v2 || tile_attr(p, tile) >> 24 != 0xFF);
}

static bool is_backdrop(const Psx *p, uint32_t layer, const Layer *l) {
  return s_game->backdrop && !(l->x & 15) && s_game->backdrop(p, layer, l->x, l->y);
}
/* A coluna tx num fundo de uma tela só: fora dela, a tela se repete. */
static int backdrop_column(const Layer *l, int tx) {
  const int n = PSX_SCREEN_W / 16, first = l->x >> 4, d = (tx - first) % n;
  return first + (d < 0 ? d + n : d);
}

/* Alguma camada tem cenário na coluna x da tela? */
static bool column_filled(const Psx *p, const Frame *f, int x) {
  for (uint32_t i = 0; i < 3; i++) {
    const Layer *l = &f->layer[i];
    if (!l->drawn) continue;
    int tx = (l->x + x) >> 4;
    if (is_backdrop(p, i, l)) tx = backdrop_column(l, tx);
    for (int r = 0; r <= 15; r++)
      if (tile_drawn(p, tile_at(p, i, tx, (l->y >> 4) + r))) return true;
  }
  return false;
}

/* Colunas pretas nas beiras: onde o mapa acaba e, com a opção, o que passa
 * dos limites da câmera, que o original nunca mostra (outra sala, sobras). */
static void find_bars(const Psx *p, Frame *f) {
  int e = s_margin, left = 0, right = 0;
  while (left < e && !column_filled(p, f, left - e)) left++;
  while (right < e && !column_filled(p, f, PSX_SCREEN_W - 1 + e - right)) right++;
  int cam = f->layer[0].x, lo = xps_s16(p, layer_at(0) + 0x1E), hi = xps_s16(p, layer_at(0) + 0x1C);
  /* Câmera presa num trecho curto (chefes) ou fora dos limites (fases que
   * andam sozinhas): o cenário continua dos lados. */
  bool boss = xps_u8(p, s_game->engine + XPS_BOSS_ON) != 0;
  if (s_bars && f->layer[0].drawn && cam >= lo && cam <= hi && hi - lo > 64 && !boss) {
    if (e - (cam - lo) > left) left = e - (cam - lo);
    if (e - (hi - cam) > right) right = e - (hi - cam);
  }
  if (s_game->screen_only && s_game->screen_only(p)) left = right = e;
  f->bar_l = left;
  f->bar_r = right;
}

/* --- ganchos da imagem ------------------------------------------------------------- */

static void scene_begin(Psx *p, int buf, PsxSceneFrame *out) {
  Frame *f = &s_frame[buf];
  if (f->taken) { /* nada foi anotado desde a última vez: tela sem cenário nem objetos */
    for (int i = 0; i < XPS_POOLS; i++) f->pool[i].n = 0;
    memset(f->layer, 0, sizeof(f->layer));
  }
  f->taken = true;
  if (s_mid) {
    find_motion(p, f, &s_frame[buf ^ 1]);
    out->halves = find_halves(f);
  }
  if (s_marks) {
    xps_glow_begin(p, buf);
    Pool *q = &f->pool[XPS_POOL_OBJ];
    for (int i = 0; i < q->n; i++)
      q->at[i].mark = q->at[i].kind == OWNER_OBJ ? xps_glow_object(p, buf, q->at[i].key) : 0;
  }
  bool stage = f->layer[0].drawn || f->layer[1].drawn || f->layer[2].drawn;
  out->wide = s_margin > 0 && stage && xps_u8(p, s_game->engine) == s_game->playing;
  f->bar_l = f->bar_r = 0;
  if (out->wide) find_bars(p, f);
}

static const Owner *owner_of(int buf, uint32_t addr) {
  int pool = pool_of(buf, addr);
  if (pool == XPS_POOLS) return NULL;
  const Pool *q = &s_frame[buf].pool[pool];
  if (!q->n || addr < q->at[0].start) return NULL;
  int lo = 0, hi = q->n - 1;
  while (lo < hi) {
    int m = (lo + hi + 1) / 2;
    if (q->at[m].start <= addr) lo = m;
    else hi = m - 1;
  }
  return &q->at[lo];
}

static void scene_prim(Psx *p, int buf, uint32_t addr, PsxPrimMove *m) {
  if (!addr) return;
  const Owner *o = owner_of(buf, addr & 0x1FFFFFu);
  if (!o) return;
  m->mid_x = o->mx;
  m->mid_y = o->my;
  if (s_marks && o->kind == OWNER_OBJ) m->mark = o->mark;
  if (s_marks && o->kind == OWNER_LAYER && o->key < 3) 
    m->mark = xps_glow_tile(buf, o->key, s_front, xps_u16(p, addr + 14));
  if (!s_hud_edge) return;
  if (o->kind == OWNER_HUD_LEFT || o->kind == OWNER_HUD_RIGHT) {
    /* O mod Tweaks do X5 põe peças que não passam pela rotina do HUD: nas
     * reservas que são só dele, o lado é o da posição de cada uma. */
    const int pool = pool_of(buf, addr & 0x1FFFFFu);
    const bool alone = s_game->pool[XPS_POOL_HUD].size && (pool == XPS_POOL_HUD || pool == XPS_POOL_GAUGE);
    const bool right = alone ? xps_s16(p, addr + 8) > PSX_SCREEN_W / 2 : o->kind == OWNER_HUD_RIGHT;
    m->x = right ? s_margin : -s_margin;
  }
}

/* O jogo desenha 21 x 16 quadrados a partir do canto da tela. Desenha os que
 * faltam para cobrir as margens e o deslocamento do quadro do meio. front: 1
 * para os quadrados na frente dos objetos; moved: só os que o mod tirou da
 * camada 0 (front_tiles), que entram na lista dada. */
static void draw_margins(Psx *p, int buf, uint32_t layer, int front, bool moved, int view, bool wide) {
  const Layer *l = &s_frame[buf].layer[layer];
  int e = wide ? s_margin : 0;
  int mx = psx_scene_mid_x(view, l->mx), my = psx_scene_mid_y(view, l->my);
  if (!e && !mx && !my) return;
  bool marked = layer == 0 && front_tiles(p), backdrop = is_backdrop(p, layer, l);
  const int drawn = backdrop ? 20 : 21; /* colunas da tela original; num fundo de uma tela a última é vazia */
  uint32_t list = moved ? 5u : front ? layer + 3u : layer;
  int cx = l->x >> 4, cy = l->y >> 4, fx = l->x & 15, fy = l->y & 15;
  psx_scene_set_half(p, (l->mx & 1 ? PSX_HALF_X : 0) | (l->my & 1 ? PSX_HALF_Y : 0));
  int c0 = (fx - e - mx) >> 4, c1 = (fx + PSX_SCREEN_W + e - mx + 15) >> 4;
  int r0 = (fy - my) >> 4, r1 = (fy + PSX_SCREEN_H - my + 15) >> 4;
  for (int r = r0; r < r1; r++)
    for (int c = c0; c < c1; c++) {
      if (c >= 0 && c < drawn && r >= 0 && r < 16) {
        c = drawn - 1;
        continue;
      }
      uint16_t t = tile_at(p, layer, backdrop ? backdrop_column(l, cx + c) : cx + c, cy + r);
      if (!tile_drawn(p, t)) continue;
      uint32_t at = tile_attr(p, t);
      if (moved != (marked && (at >> 31))) continue;
      if (!moved && (t >> 15) != front) continue;
      uint32_t clut = ((at & 0xF000u) >> 6) + 0x7900u + ((at & 0xF00u) >> 8);
      if (s_game->tiles_v2) clut += (at >> 24 & 0x40u) << 4;
      uint32_t uv = ((at & 0xF0000u) >> 12) | ((at & 0xF00000u) >> 8);
      uint32_t page = at >> 24 & (s_game->tiles_v2 ? 0x3Fu : 7u);
      if (page >= s_game->tile_pages) continue;
      uint32_t mode = xps_u32(p, s_game->tile_modes + (list * s_game->tile_pages + page) * 8u + 4);
      psx_scene_sprite(p, view, c * 16 - fx + mx, r * 16 - fy + my, 16, uv | clut << 16, mode, (t & 0x4000u) != 0,
                       s_marks ? xps_glow_tile(buf, layer, front, (uint16_t)clut) : 0);
    }
}

static void margins(Psx *p, int buf, uint32_t layer, int front) {
  Frame *f = &s_frame[buf];
  Layer *l = &f->layer[layer];
  bool moved = layer == 2 && front && f->layer[0].drawn && front_tiles(p);
  if ((!l->drawn && !moved) || l->margin[front]) return;
  l->margin[front] = true;
  bool wide = psx_scene_wide(p);
  for (int view = wide ? PSX_VIEW_FULL : PSX_VIEW_MID; view < PSX_VIEWS; view++) {
    if (!psx_scene_drawing(p, view)) continue;
    if (moved) draw_margins(p, buf, 0, front, true, view, wide);
    if (l->drawn) draw_margins(p, buf, layer, front, false, view, wide);
  }
}

#define HUD_SLOT 3 /* na lista de ordenação: depois de todo o cenário e dos objetos */

/* As margens de cada camada entram na lista junto com ela: antes do primeiro
 * grupo de quadrados que o jogo pôs, ou no lugar dela na lista de ordenação
 * quando a tela original não mostra nenhum. */
static void scene_node(Psx *p, int buf, uint32_t addr) {
  const uint32_t pages = s_game->tile_pages, screen = 6u * pages;
  uint32_t modes = (s_game->tile_modes & 0x1FFFFFu) + (uint32_t)buf * screen * 8u;
  if (addr - modes < screen * 8u) {
    uint32_t list = (addr - modes) / (pages * 8u);
    s_front = list >= 3;
    margins(p, buf, list % 3, list >= 3);
    return;
  }
  uint32_t order = (xps_u32(p, s_game->draw_info) & 0x1FFFFFu) + 0x70u;
  if (addr - order >= 48u) return;
  int slot = (int)((addr - order) / 4u);
  if (slot == HUD_SLOT) psx_scene_bars(p, s_frame[buf].bar_l, s_frame[buf].bar_r);
  for (uint32_t i = 0; i < 3; i++)
    for (int front = 0; front < 2; front++) {
      const Layer *l = &s_frame[buf].layer[i];
      if (l->slot[front] != slot || l->margin[front]) continue;
      bool any = false;
      uint32_t heads = s_game->tile_heads + ((uint32_t)buf * screen + (i + (front ? 3u : 0u)) * pages) * 4u;
      for (uint32_t b = 0; b < pages && !any; b++) any = xps_u32(p, heads + b * 4u) != 0;
      if (!any) margins(p, buf, i, front);
    }
}

static const PsxSceneHooks k_hooks = {scene_begin, scene_node, scene_prim};

/* --- opções -------------------------------------------------------------------------- */

void xps_view_set(Psx *p, int margin, bool mid, bool marks) {
  s_margin = margin > PSX_MARGIN_MAX ? PSX_MARGIN_MAX : margin < 0 ? 0 : margin;
  s_mid = mid;
  s_marks = marks;
  psx_scene_config(p, s_margin, mid, marks, &k_hooks);
}
void xps_view_set_hud_edge(bool edge) { s_hud_edge = edge; }
void xps_view_set_bars(bool bars) { s_bars = bars; }

size_t xps_view_side_size(void) { return sizeof(s_frame); }
void xps_view_side_save(uint8_t *side) { memcpy(side, s_frame, sizeof(s_frame)); }
void xps_view_after_load(Psx *p, const uint8_t *side) {
  if (side) memcpy(s_frame, side, sizeof(s_frame));
  else memset(s_frame, 0, sizeof(s_frame));
  /* de um arquivo: os contadores são índices */
  for (int b = 0; b < 2; b++)
    for (int i = 0; i < XPS_POOLS; i++)
      if (s_frame[b].pool[i].n < 0 || s_frame[b].pool[i].n > OWNERS_MAX) memset(&s_frame[b], 0, sizeof(s_frame[b]));
  psx_scene_reset(p);
}

void xps_view_check(const Psx *p, long *tiles, long *wrong) {
  if (xps_u8(p, s_game->engine) != s_game->playing) return;
  for (uint32_t i = 0; i < 3; i++) {
    if (!xps_u8(p, layer_at(i) + 3)) continue;
    int x, y;
    layer_scroll(p, i, &x, &y);
    int cx = x >> 4, cy = y >> 4;
    for (int r = 0; r < 16; r++)
      for (int c = 0; c < 21; c++) {
        uint32_t at = i * 1024u + (uint32_t)(((cy + r) & 31) * 32 + ((cx + c) & 31));
        uint16_t have = xps_u16(p, s_game->tile_cache + at * 2u);
        ++*tiles;
        if (have != tile_at(p, i, cx + c, cy + r)) ++*wrong;
      }
  }
}

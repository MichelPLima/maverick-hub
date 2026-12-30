/* Ver xps_glow.h. */
#include "xps_glow.h"

#include <string.h>

#include "psx_scene.h"
#include "xps.h"

/* Códigos: 0 tela limpa; 1 a 6 as três camadas, atrás e na frente dos
 * objetos; 7 em diante cenário aceso, um por regra; 0x20 em diante objetos;
 * 0x80 em diante objetos que são luz (e o personagem), que aparecem mesmo
 * translúcidos. */
enum { CODE_LAYER = 1, CODE_SCENERY = 7, CODE_OBJECT = 0x20, CODE_LIT = PSX_MARK_SOLID };
#define SCENERY_CODES (CODE_OBJECT - CODE_SCENERY)

typedef struct Table {
  bool playing, charging;
  uint8_t stage, area;
  int objects, lit;
  uint32_t key[256];
  uint8_t kind[256];
  int scenery;                         /* regras em uso */
  uint32_t scenery_key[SCENERY_CODES]; /* camada e regra */
  const XpsGlowScenery *rule[SCENERY_CODES];
} Table;
static Table s_table[2];
static const XpsGlowGame *G;

void xps_glow_set(const XpsGlowGame *game) {
  if (G == game) return;
  G = game;
  memset(s_table, 0, sizeof(s_table));
}

/* --- objetos ------------------------------------------------------------------- */

static bool listed(const XpsGlowType *t, uint32_t id, uint32_t sub) {
  for (; t && t->id != 255; t++)
    if (t->id == id) return t->sub == XPS_GLOW_ALL || (sub < 32 && t->sub >> sub & 1);
  return false;
}

static int kind_of(const Psx *p, uint32_t obj, uint32_t id) {
  if (obj == G->player || obj == G->ride[0] || obj == G->ride[1]) return GLOW_PLAYER;
  for (int i = 0; i < G->pool_count; i++) {
    const XpsGlowPool *q = &G->pools[i];
    if (obj - q->at < q->count * q->size && listed(q->types, id, xps_u8(p, obj + 2)) != q->except) return q->kind;
  }
  return PSX_GLOW_OBJECT;
}

uint8_t xps_glow_object(const Psx *p, int buf, uint32_t key) {
  Table *t = &s_table[buf];
  for (int c = CODE_OBJECT; c < t->objects; c++)
    if (t->key[c] == key) return (uint8_t)c;
  for (int c = CODE_LIT; c < t->lit; c++)
    if (t->key[c] == key) return (uint8_t)c;
  int kind = kind_of(p, key >> 8 | 0x80000000u, key & 255);
  bool lit = kind <= GLOW_PLAYER;
  int *next = lit ? &t->lit : &t->objects;
  if (*next == (lit ? 256 : CODE_LIT)) return 0;
  t->key[*next] = key;
  t->kind[*next] = (uint8_t)kind;
  return (uint8_t)(*next)++;
}

/* --- cenário ---------------------------------------------------------------------- */

uint8_t xps_glow_tile(int buf, uint32_t layer, int front, uint16_t clut) {
  Table *t = &s_table[buf];
  uint8_t plain = (uint8_t)(CODE_LAYER + layer + (front ? 3u : 0u));
  for (int i = 0; i < G->scenery_count; i++) {
    const XpsGlowScenery *e = &G->scenery[i];
    int c = clut - G->clut;
    if (e->stage != t->stage || e->layer != layer || e->area != t->area || c < e->clut || c > e->clut_end)
      continue;
    uint32_t key = plain | (uint32_t)i << 8;
    int k = 0;
    while (k < t->scenery && t->scenery_key[k] != key) k++;
    if (k == SCENERY_CODES) return plain;
    if (k == t->scenery) {
      t->scenery_key[k] = key;
      t->rule[k] = e;
      t->scenery++;
    }
    return (uint8_t)(CODE_SCENERY + k);
  }
  return plain;
}

/* --- quadro -------------------------------------------------------------------------- */

void xps_glow_begin(const Psx *p, int buf) {
  Table *t = &s_table[buf];
  t->objects = CODE_OBJECT;
  t->lit = CODE_LIT;
  t->scenery = 0;
  t->stage = xps_u8(p, G->engine + XPS_STAGE);
  t->area = xps_u8(p, G->engine + XPS_AREA);
  t->playing = xps_u8(p, G->engine) == G->playing && xps_u8(p, G->engine + 1) == 0;
  t->charging = xps_u8(p, G->player + 0x9B) || xps_u8(p, G->player + 0x9C);
}

static int plane(const Table *t, int code) {
  int layer = (code - CODE_LAYER) % 3;
  if (code >= CODE_LAYER + 3) return PSX_GLOW_FRONT;
  bool near = !layer || (t->stage < G->stages && t->area < 2 && G->near_layers[t->stage][t->area] >> layer & 1);
  return near ? PSX_GLOW_TERRAIN : PSX_GLOW_FAR;
}

void xps_glow_info(const Psx *p, PsxGlowInfo *out) {
  int buf = psx_scene_shown(p);
  memset(out, 0, sizeof(*out));
  if (buf < 0) return;
  const Table *t = &s_table[buf];
  out->playing = t->playing;
  out->charging = t->charging;
  for (int c = CODE_LAYER; c < CODE_LAYER + 6; c++) out->kind[c] = (uint8_t)plane(t, c);
  for (int k = 0; k < t->scenery; k++) {
    out->kind[CODE_SCENERY + k] = (uint8_t)plane(t, (int)(t->scenery_key[k] & 255));
    out->scenery[CODE_SCENERY + k] = t->rule[k]->light;
  }
  for (int c = CODE_OBJECT; c < t->lit; c++) {
    if (c >= t->objects && c < CODE_LIT) continue;
    out->kind[c] = t->kind[c];
    out->object[c] = t->key[c];
  }
}

/* Ver mmx4_glow.h. Os tipos dos objetos e o que cada um é estão em
 * docs/context/mmx4-motor.md, "Aprimoramentos visuais". */
#include "mmx4_glow.h"

#include <string.h>

#include "mmx4_ram.h"
#include "psx_scene.h"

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
  int scenery;                      /* regras em uso */
  uint32_t scenery_key[SCENERY_CODES]; /* camada e regra */
  const struct Emissive *rule[SCENERY_CODES];
} Table;
static Table s_table[2];

/* --- objetos ------------------------------------------------------------------- */

typedef struct Pool {
  uint32_t at, count, size;
} Pool;
static const Pool k_main = {X4_MAIN_OBJECTS, X4_MAIN_COUNT, X4_MAIN_SIZE};
static const Pool k_visual = {X4_VISUAL_OBJECTS, X4_VISUAL_COUNT, X4_VISUAL_SIZE};
static const Pool k_shot = {X4_SHOT_OBJECTS, 32, 0x9C};
static const Pool k_weapon = {X4_WEAPON_OBJECTS, X4_WEAPON_COUNT, X4_WEAPON_SIZE};
static const Pool k_item = {X4_ITEM_OBJECTS, 32, 0x8C};
static const Pool k_misc = {X4_MISC_OBJECTS, 64, 0x60};
static const Pool k_quad = {X4_QUAD_OBJECTS, 32, 0x60};
static const Pool k_charge = {X4_CHARGE_OBJECTS, 2, 0x50};

static bool in(const Pool *q, uint32_t obj) { return obj - q->at < q->count * q->size; }

/* Tipos que são luz (levantados com psx-run --objects). sub: bits dos
 * subtipos, dos 0 a 31; ~0: todos. */
typedef struct LitType {
  uint8_t id;
  uint32_t sub;
} LitType;
#define ALL 0xFFFFFFFFu
#define END {255, 0}
static const LitType k_main_lit[] = {{20, ALL}, {42, ALL}, {59, ALL}, {62, ALL}, END};
static const LitType k_shot_dark[] = { /* os tiros são luz, menos estes: lâminas, bombas, gelo, pedaços, mísseis */
    {0, ALL}, {1, ALL}, {5, ALL}, {7, ALL}, {8, ALL}, {9, ALL}, {10, ALL}, {12, ALL}, {17, ALL}, {19, ALL}, {21, ALL},
    {25, ALL}, {28, ALL}, {29, ALL}, {30, ALL}, {35, ALL}, {37, ALL}, {38, ALL}, {39, ALL}, {43, ALL}, {57, ALL}, END};
static const LitType k_visual_lit[] = {
    {1, 1u << 0}, {2, ALL}, {3, 1u << 0 | 1u << 1 | 1u << 4 | 1u << 12}, {4, ALL}, {11, ALL}, {12, 0x5Eu}, {13, ALL},
    {15, ALL}, {16, ALL}, {20, ALL}, {21, ALL}, {25, ALL}, {26, ALL}, {30, ALL}, {31, ALL}, {32, ALL}, {33, ALL},
    {37, ALL}, END};
static const LitType k_misc_lit[] = {{11, ALL}, {17, ALL}, {24, ALL}, {25, ALL}, {27, ALL},
                                     {33, ALL}, {36, ALL}, {38, ALL}, {39, ALL}, {55, ALL}, END};
static const LitType k_quad_lit[] = {{4, ALL}, {9, ALL}, {10, ALL}, {14, ALL}, {15, ALL}, {16, ALL}, END};

static bool listed(const LitType *t, uint32_t id, uint32_t sub) {
  for (; t->id != 255; t++)
    if (t->id == id) return t->sub == ALL || (sub < 32 && t->sub >> sub & 1);
  return false;
}

static int kind_of(const Psx *p, uint32_t obj, uint32_t id) {
  uint32_t sub = x4_u8(p, obj + 2);
  if (obj == X4_PLAYER || obj == X4_RIDE) return GLOW_PLAYER;
  if (in(&k_charge, obj)) return GLOW_CHARGE;
  if (in(&k_weapon, obj)) return GLOW_SHOT;
  if (in(&k_shot, obj) && !listed(k_shot_dark, id, sub)) return GLOW_ESHOT;
  if (in(&k_quad, obj) && listed(k_quad_lit, id, sub)) return GLOW_ESHOT;
  if (in(&k_main, obj) && listed(k_main_lit, id, sub)) return GLOW_FX;
  if (in(&k_visual, obj) && listed(k_visual_lit, id, sub)) return GLOW_FX;
  if (in(&k_misc, obj) && listed(k_misc_lit, id, sub)) return GLOW_FX;
  if (in(&k_item, obj) && id == 2) return GLOW_ITEM;
  return PSX_GLOW_OBJECT;
}

uint8_t mmx4_glow_object(const Psx *p, int buf, uint32_t key) {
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

/* Paletas do cenário que são luz: lava, lâmpadas, janelas, letreiros. */
typedef struct Emissive {
  uint8_t stage, area, layer;
  uint8_t clut, clut_end; /* 0x7900 +; a última também vale */
  PsxGlowScenery light;
} Emissive;
static const Emissive k_emissive[] = {
    /* Sky Lagoon */
    {0, 0, 0, 0xCF, 0xCF, {170, 100, 150, 110}},
    {0, 0, 1, 0xCF, 0xCF, {170, 100, 150, 110}},
    {0, 0, 0, 0x86, 0x86, {170, 120, 190, 130}},
    {0, 0, 1, 0xC8, 0xC8, {150, 100, 180, 60}},
    {0, 0, 2, 0x43, 0x45, {140, 40, 120, 0}},
    {0, 1, 1, 0x80, 0x80, {170, 140, 170, 120}},
    {0, 1, 1, 0x87, 0x87, {150, 130, 150, 90}},
    /* Jungle */
    {1, 0, 2, 0x8A, 0x8B, {140, 100, 200, 100}},
    {1, 1, 1, 0x8C, 0x8C, {140, 100, 200, 110}},
    /* Snow Base */
    {2, 1, 0, 0x40, 0x40, {180, 110, 160, 100}},
    {2, 1, 1, 0x40, 0x40, {180, 110, 160, 100}},
    {2, 1, 2, 0x40, 0x40, {180, 110, 160, 100}},
    {2, 1, 2, 0x83, 0x83, {110, 110, 160, 50}},
    /* Bio Laboratory: a coluna de luz, os degraus e as lâmpadas */
    {3, 0, 1, 0x01, 0x01, {120, 0, 120, 110}},
    {3, 0, 1, 0x03, 0x05, {180, 150, 180, 90}},
    {3, 0, 0, 0x81, 0x81, {170, 120, 200, 140}},
    {3, 0, 1, 0xC8, 0xC9, {130, 110, 200, 80}},
    {3, 1, 1, 0x01, 0x01, {120, 0, 120, 110}},
    {3, 1, 1, 0x03, 0x05, {180, 150, 180, 90}},
    {3, 1, 0, 0x46, 0x46, {170, 120, 200, 140}},
    {3, 1, 0, 0x81, 0x81, {150, 120, 200, 140}},
    {3, 1, 0, 0x85, 0x85, {150, 120, 200, 120}},
    {3, 1, 0, 0x43, 0x43, {160, 110, 160, 90}},
    {3, 1, 1, 0xC8, 0xC9, {130, 110, 200, 80}},
    /* Volcano */
    {4, 0, 1, 0x4B, 0x4B, {130, 100, 130, 110}},
    {4, 0, 2, 0x48, 0x49, {120, 100, 170, 120}},
    {4, 1, 1, 0x43, 0x43, {130, 80, 110, 90}},
    {4, 1, 2, 0x48, 0x49, {120, 100, 170, 120}},
    /* Marine Base */
    {5, 0, 0, 0x02, 0x02, {130, 100, 200, 120}},
    {5, 0, 2, 0x4C, 0x4C, {150, 110, 140, 70}},
    {5, 0, 2, 0xC0, 0xC0, {150, 110, 160, 90}},
    /* Cyber Space */
    {6, 0, 1, 0x03, 0x05, {130, 90, 180, 70}},
    {6, 0, 1, 0xC6, 0xC6, {150, 90, 180, 70}},
    {6, 0, 2, 0x0F, 0x0F, {110, 80, 150, 0}},
    {6, 0, 0, 0x0E, 0x0E, {170, 120, 120, 60}},
    {6, 1, 0, 0x06, 0x06, {140, 100, 200, 130}},
    {6, 1, 0, 0x09, 0x09, {170, 120, 120, 60}},
    {6, 1, 0, 0x0B, 0x0B, {140, 120, 190, 120}},
    {6, 1, 1, 0x41, 0x41, {150, 90, 180, 70}},
    {6, 1, 1, 0x43, 0x43, {130, 90, 180, 70}},
    {6, 1, 1, 0x0F, 0x0F, {130, 90, 150, 60}},
    {6, 1, 2, 0x44, 0x44, {110, 80, 150, 0}},
    /* Air Force */
    {7, 0, 0, 0xC4, 0xC5, {150, 90, 160, 70}},
    {7, 0, 0, 0xC7, 0xC8, {150, 90, 160, 70}},
    {7, 0, 2, 0xCF, 0xCF, {150, 0, 100, 0}},
    {7, 1, 0, 0x08, 0x0A, {170, 100, 160, 80}},
    {7, 1, 0, 0x83, 0x84, {130, 80, 170, 60}},
    {7, 1, 2, 0xCF, 0xCF, {150, 0, 100, 0}},
    /* Military Train: o túnel */
    {8, 1, 1, 0x85, 0x85, {160, 120, 220, 180}},
    {8, 1, 1, 0x8A, 0x8A, {150, 80, 160, 100}},
    {8, 1, 1, 0xC4, 0xC4, {150, 110, 220, 180}},
    /* Space Port */
    {10, 0, 0, 0x0E, 0x0E, {150, 110, 180, 110}},
    {10, 0, 0, 0x43, 0x43, {160, 110, 180, 80}},
    {10, 0, 0, 0x47, 0x47, {170, 120, 170, 60}},
    {10, 0, 0, 0x4F, 0x4F, {160, 120, 180, 80}},
    {10, 0, 1, 0x08, 0x08, {140, 110, 170, 60}},
    {10, 0, 1, 0x8C, 0x8C, {140, 90, 170, 60}},
    /* Final Weapon */
    {11, 0, 0, 0x4C, 0x4C, {170, 90, 180, 110}},
    {11, 0, 0, 0x4D, 0x4E, {130, 70, 130, 100}},
    {11, 1, 0, 0x01, 0x02, {160, 130, 190, 140}},
    {11, 1, 0, 0x4D, 0x4E, {130, 70, 130, 100}},
    {11, 1, 0, 0x83, 0x83, {130, 110, 180, 60}},
    {12, 0, 1, 0x05, 0x05, {130, 80, 120, 100}},
    {12, 0, 0, 0x06, 0x06, {130, 110, 120, 100}},
    {12, 0, 0, 0xC7, 0xC7, {160, 80, 200, 110}},
    {12, 0, 0, 0xCC, 0xCE, {150, 110, 160, 50}},
    {12, 1, 1, 0x48, 0x48, {160, 130, 170, 110}},
};

uint8_t mmx4_glow_tile(int buf, uint32_t layer, int front, uint16_t clut) {
  Table *t = &s_table[buf];
  uint8_t plain = (uint8_t)(CODE_LAYER + layer + (front ? 3u : 0u));
  for (size_t i = 0; i < sizeof(k_emissive) / sizeof(k_emissive[0]); i++) {
    const Emissive *e = &k_emissive[i];
    int c = clut - 0x7900;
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

void mmx4_glow_begin(const Psx *p, int buf) {
  Table *t = &s_table[buf];
  t->objects = CODE_OBJECT;
  t->lit = CODE_LIT;
  t->scenery = 0;
  t->stage = x4_u8(p, X4_STAGE);
  t->area = x4_u8(p, X4_AREA);
  t->playing = x4_u8(p, X4_ENGINE) == 6 && x4_u8(p, X4_ENGINE + 1) == 0;
  t->charging = x4_u8(p, X4_PLAYER + 0x9B) || x4_u8(p, X4_PLAYER + 0x9C);
}

/* Camadas 1 e 2 que andam junto com a primeira: são o mesmo plano, e não o
 * fundo distante (medido andando pelas fases). */
static const uint8_t k_near[13][2] = {{2, 2}, {2, 2}, {0, 6}, {2, 2}, {0, 2}, {0, 2}, {0, 0},
                                      {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {2, 2}};

static int plane(const Table *t, int code) {
  int layer = (code - CODE_LAYER) % 3;
  if (code >= CODE_LAYER + 3) return PSX_GLOW_FRONT;
  bool near = !layer || (t->stage < 13 && t->area < 2 && k_near[t->stage][t->area] >> layer & 1);
  return near ? PSX_GLOW_TERRAIN : PSX_GLOW_FAR;
}

static void info(const Psx *p, PsxGlowInfo *out) {
  int buf = psx_scene_shown(p);
  memset(out, 0, sizeof(*out));
  if (buf < 0) return;
  const Table *t = &s_table[buf];
  out->playing = t->playing;
  out->charging = t->charging;
  for (int c = CODE_LAYER; c < CODE_LAYER + 6; c++) out->kind[c] = (uint8_t)plane(t, c);
  for (int k = 0; k < t->scenery; k++) {
    out->kind[CODE_SCENERY + k] = (uint8_t)plane(t, t->scenery_key[k] & 255);
    out->scenery[CODE_SCENERY + k] = t->rule[k]->light;
  }
  for (int c = CODE_OBJECT; c < t->lit; c++) {
    if (c >= t->objects && c < CODE_LIT) continue;
    out->kind[c] = t->kind[c];
    out->object[c] = t->key[c];
  }
}

const PsxGlowGame g_mmx4_glow = {"mmx4", info};

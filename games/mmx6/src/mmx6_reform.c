/* Ver mmx6_reform.h. */
#include "mmx6_reform.h"

#include <stdio.h>

#include "mmx6_magma.h"
#include "mmx6_names.h"
#include "mmx6_nightmare.h"
#include "mmx6_ram.h"
#include "mmx6_rescue.h"
#include "mmx6_rules.h"

const char *const mmx6_reform_names[MMX6_REFORM_COUNT + 1] = {"magma", "amazon", "north", "recycle", "museum", "inami", "laser", "labs", "rescue", "nightmare", "bosses", "ranks", NULL};

static uint32_t s_mask;

void mmx6_reform_set(uint32_t mask) {
  s_mask = mask;
  mmx6_magma_set_enabled((mask >> MMX6_REFORM_MAGMA & 1u) != 0);
  mmx6_rules_set(mask);
  mmx6_rescue_set_enabled((mask >> MMX6_REFORM_RESCUE & 1u) != 0);
  mmx6_nightmare_set_enabled((mask >> MMX6_REFORM_NIGHTMARE & 1u) != 0);
}

bool mmx6_reform_parse(const char *text, uint32_t *mask) { return mmx6_names_parse(mmx6_reform_names, text, mask); }

/* --- tabelas --------------------------------------------------------------------- */

/* A volta de uma chamada no fim da carga de uma fase: o código e os objetos
 * dela, as telas e a cópia de reserva já estão na memória. */
#define STAGE_LOADED 0x800142CCu
#define SCREEN_GRIDS 0x800762E0u /* [fase][2]: a grade de telas, que o começo da fase copia */

static bool same_record(const Psx *p, uint32_t at, const Mmx6Record *r) {
  return xps_u8(p, at + 1) == r->type && xps_u8(p, at + 2) == r->sub && xps_u8(p, at + 3) == r->kind && xps_u16(p, at + 4) == r->x &&
         xps_u16(p, at + 6) == r->y;
}

static uint32_t record_at(const Psx *p, const Mmx6StageEdit *e, uint32_t index) {
  const uint32_t lists = index & MMX6_FIXED ? X6_FIXED_LISTS : X6_RECORD_LISTS;
  return xps_u32(p, lists + e->stage * 8u + e->area * 4u) + (index & ~MMX6_FIXED) * X6_RECORD_SIZE;
}

/* Endereço de um bloco na cópia de reserva do cenário. */
static uint32_t block_at(const Psx *p, uint32_t layer, uint32_t x, uint32_t y) {
  const uint32_t w = xps_u8(p, X6_LAYOUT_WIDTH), h = xps_u8(p, X6_LAYOUT_HEIGHT);
  const uint32_t grid = xps_u32(p, SCREEN_GRIDS + xps_u8(p, X6_STAGE) * 8u + xps_u8(p, X6_AREA) * 4u) + layer * w * h;
  const uint32_t screen = xps_u8(p, grid + y / X6_SCREEN_BLOCKS * w + x / X6_SCREEN_BLOCKS);
  return xps_u32(p, X6_MAP_COPY) + screen * X6_SCREEN_SIZE + (y % X6_SCREEN_BLOCKS * X6_SCREEN_BLOCKS + x % X6_SCREEN_BLOCKS) * 2u;
}

/* FNV-1a, por blocos: na ordem da tabela, destino e origem de cada um. */
static uint32_t hash_blocks(const Psx *p, const Mmx6StageEdit *e) {
  uint32_t hash = 0x811C9DC5u;
  for (uint32_t i = 0; i < e->block_count; i++) {
    const Mmx6BlockCopy *c = &e->blocks[i];
    for (uint32_t y = 0; y < c->h; y++)
      for (uint32_t x = 0; x < c->w; x++) {
        hash = (hash ^ xps_u16(p, block_at(p, e->layer, c->to_x + x, c->to_y + y))) * 0x01000193u;
        hash = (hash ^ xps_u16(p, block_at(p, e->layer, c->from_x + x, c->from_y + y))) * 0x01000193u;
      }
  }
  return hash;
}

static bool is_original(const Psx *p, const Mmx6StageEdit *e) {
  if (e->block_count && hash_blocks(p, e) != e->blocks_hash) return false;
  for (uint32_t i = 0; i < e->record_count; i++)
    if (!same_record(p, record_at(p, e, e->records[i].index), &e->records[i].was)) return false;
  for (uint32_t i = 0; i < e->word_count; i++)
    if (xps_u32(p, e->words[i].at) != e->words[i].was) return false;
  return true;
}

static void code_changed(Psx *p, uint32_t at) {
  if (p->host.code_changed) p->host.code_changed(p, at & ~3u, 4);
}

static void apply(Psx *p, const Mmx6StageEdit *e) {
  for (uint32_t i = 0; i < e->block_count; i++) {
    const Mmx6BlockCopy *c = &e->blocks[i];
    for (uint32_t y = 0; y < c->h; y++)
      for (uint32_t x = 0; x < c->w; x++) psx_wr16(p, block_at(p, e->layer, c->to_x + x, c->to_y + y), xps_u16(p, block_at(p, e->layer, c->from_x + x, c->from_y + y)), 0);
  }
  for (uint32_t i = 0; i < e->record_count; i++) {
    const uint32_t at = record_at(p, e, e->records[i].index);
    const Mmx6Record *r = &e->records[i].now;
    psx_wr8(p, at + 1, r->type, 0);
    psx_wr8(p, at + 2, r->sub, 0);
    psx_wr8(p, at + 3, r->kind, 0);
    psx_wr16(p, at + 4, r->x, 0);
    psx_wr16(p, at + 6, r->y, 0);
  }
  for (uint32_t i = 0; i < e->word_count; i++) {
    psx_wr32(p, e->words[i].at, e->words[i].now, 0);
    code_changed(p, e->words[i].at);
  }
}

static void set_numbers(Psx *p) {
  for (int i = 0; i < mmx6_number_edit_count; i++) {
    const Mmx6NumberEdit *e = &mmx6_number_edits[i];
    const bool enabled = (s_mask >> e->part & 1u) != 0;
    if (xps_u16(p, e->at) != (enabled ? e->was : e->now)) continue;
    psx_wr16(p, e->at, enabled ? e->now : e->was, 0);
    code_changed(p, e->at);
  }
}

static PsxBlockFn s_loaded;

static void on_loaded(Psx *p) {
  set_numbers(p);
  const uint8_t stage = xps_u8(p, X6_STAGE), area = xps_u8(p, X6_AREA);
  for (int i = 0; i < mmx6_stage_edit_count; i++) {
    const Mmx6StageEdit *e = &mmx6_stage_edits[i];
    if (!(s_mask >> e->part & 1u) || e->stage != stage || e->area != area) continue;
    if (is_original(p, e)) apply(p, e);
    else fprintf(stderr, "mmx6: a fase %02X-%d do disco não é a original, e a reforma dela não entra\n", stage, area);
  }
  xps_original(p, s_loaded);
}

void mmx6_reform_install(PsxBlockFn *table) {
  xps_hook(table, STAGE_LOADED, on_loaded, &s_loaded);
  mmx6_magma_install(table);
  mmx6_rules_install(table);
  mmx6_rescue_install(table);
  mmx6_nightmare_install(table);
}

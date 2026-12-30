/* Qual rotina gerada vale em cada endereço: ver psx_gen.h. */
#include "psx_gen.h"

#include <stdlib.h>

#include "mods/patch.h"

#define SLOTS (PSX_RAM_SIZE / 4)
#define PAGE_SHIFT 11
#define PAGES (PSX_RAM_SIZE >> PAGE_SHIFT)
#define SLOT(a) (((a) & (PSX_RAM_SIZE - 1)) >> 2)

typedef struct Next {
  int32_t fn, next;
} Next;

static const PsxGenCode *s_code;
static PsxBlockFn *s_table; /* o que o laço chama: gancho, rotina, pick ou NULL */
static PsxBlockFn *s_now;   /* a rotina escolhida; pick: ainda não; NULL: nenhuma */
static int32_t *s_first;    /* candidatas de cada endereço: índice em s_next, ou -1 */
static Next *s_next;
static int32_t *s_live;     /* rotinas em uso */
static int s_live_n;
static uint8_t *s_is_live;
static int32_t *s_none;     /* endereços sem nenhuma que bata */
static int s_none_n;
static uint8_t s_page[PAGES]; /* páginas com código conhecido */

static void pick(Psx *p);

static bool matches(const Psx *p, const PsxGenFn *f) {
  for (uint32_t i = 0; i < f->ranges; i++) {
    const PsxGenRange *r = &s_code->ranges[f->range + i];
    if (patch_crc32(p->ram + (r->start & (PSX_RAM_SIZE - 1)), r->words * 4u) != r->crc) return false;
  }
  return true;
}

/* Escolhe a rotina do endereço e a põe na tabela, onde não há gancho. */
static PsxBlockFn choose(const Psx *p, uint32_t slot) {
  for (int32_t i = s_first ? s_first[slot] : -1; i >= 0; i = s_next[i].next) {
    const PsxGenFn *f = &s_code->fns[s_next[i].fn];
    if (!matches(p, f)) continue;
    if (!s_is_live[s_next[i].fn]) s_live[s_live_n++] = s_next[i].fn;
    s_is_live[s_next[i].fn] = 1;
    for (uint32_t b = 0; b < f->blocks; b++) {
      uint32_t at = SLOT(s_code->blocks[f->block + b]);
      if (s_now[at] != pick) continue;
      s_now[at] = f->fn;
      if (s_table[at] == pick) s_table[at] = f->fn;
    }
    if (s_now[slot] == f->fn) return f->fn;
  }
  s_now[slot] = NULL;
  if (s_table[slot] == pick) s_table[slot] = NULL;
  s_none[s_none_n++] = (int32_t)slot;
  return NULL;
}

static void pick(Psx *p) {
  uint32_t slot = SLOT(p->pc);
  PsxBlockFn fn = s_now[slot];
  if (fn == pick) fn = choose(p, slot);
  if (fn) fn(p);
  else psx_interp_block(p);
}

static void undo_slot(uint32_t at, PsxBlockFn fn) {
  if (s_now[at] != fn) return;
  s_now[at] = pick;
  if (s_table[at] == fn) s_table[at] = pick;
}

/* Desfaz as escolhas que dependem das páginas marcadas. */
static void undo(const uint8_t *page) {
  int kept = 0;
  for (int i = 0; i < s_live_n; i++) {
    const PsxGenFn *f = &s_code->fns[s_live[i]];
    bool hit = false;
    for (uint32_t k = 0; k < f->ranges && !hit; k++) {
      const PsxGenRange *r = &s_code->ranges[f->range + k];
      uint32_t a = (r->start & (PSX_RAM_SIZE - 1)) >> PAGE_SHIFT;
      uint32_t b = ((r->start & (PSX_RAM_SIZE - 1)) + r->words * 4u - 1) >> PAGE_SHIFT;
      for (; a <= b && !hit; a++) hit = page[a] != 0;
    }
    if (!hit) {
      s_live[kept++] = s_live[i];
      continue;
    }
    s_is_live[s_live[i]] = 0;
    for (uint32_t b = 0; b < f->blocks; b++) undo_slot(SLOT(s_code->blocks[f->block + b]), f->fn);
  }
  s_live_n = kept;
  for (int i = 0; i < s_none_n; i++) undo_slot((uint32_t)s_none[i], NULL);
  s_none_n = 0;
}

/* host.code_changed. len 0: o jogo limpou o cache de instruções. */
static void changed(Psx *p, uint32_t addr, uint32_t len) {
  uint8_t page[PAGES] = {0};
  bool any = false;
  if (!len) {
    /* O código pode ter mudado em qualquer lugar: confere o que está em uso. */
    for (int i = 0; i < s_live_n; i++) {
      const PsxGenFn *f = &s_code->fns[s_live[i]];
      if (matches(p, f)) continue;
      for (uint32_t k = 0; k < f->ranges; k++)
        page[(s_code->ranges[f->range + k].start & (PSX_RAM_SIZE - 1)) >> PAGE_SHIFT] = 1;
      any = true;
    }
    if (any || s_none_n) undo(page);
    return;
  }
  uint32_t a = (addr & (PSX_RAM_SIZE - 1)) >> PAGE_SHIFT, b = ((addr & (PSX_RAM_SIZE - 1)) + len - 1) >> PAGE_SHIFT;
  for (; a <= b && a < PAGES; a++)
    if (s_page[a]) any = page[a] = 1;
  if (any) undo(page);
}

void psx_gen_detach(Psx *p) {
  p->host.native = NULL;
  p->host.code_changed = NULL;
  free(s_table);
  free(s_now);
  free(s_first);
  free(s_next);
  free(s_live);
  free(s_is_live);
  free(s_none);
  s_table = s_now = NULL;
  s_first = s_live = s_none = NULL;
  s_next = NULL;
  s_is_live = NULL;
  s_code = NULL;
  s_live_n = s_none_n = 0;
}

bool psx_gen_attach(Psx *p, const PsxGenCode *code) {
  psx_gen_detach(p);
  s_table = (PsxBlockFn *)calloc(SLOTS, sizeof(*s_table));
  if (!s_table) return false;
  p->host.native = s_table;
  if (!code) return true;
  uint32_t total = 0;
  for (int i = 0; i < code->fn_count; i++) total += code->fns[i].blocks;
  s_now = (PsxBlockFn *)calloc(SLOTS, sizeof(*s_now));
  s_first = (int32_t *)malloc(SLOTS * sizeof(*s_first));
  s_next = (Next *)malloc((total + 1) * sizeof(*s_next));
  s_live = (int32_t *)malloc(((size_t)code->fn_count + 1) * sizeof(*s_live));
  s_is_live = (uint8_t *)calloc((size_t)code->fn_count + 1, 1);
  s_none = (int32_t *)malloc(SLOTS * sizeof(*s_none));
  if (!s_now || !s_first || !s_next || !s_live || !s_is_live || !s_none) {
    psx_gen_detach(p);
    return false;
  }
  s_code = code;
  memset(s_page, 0, sizeof(s_page));
  memset(s_first, 0xFF, SLOTS * sizeof(*s_first));
  int32_t n = 0;
  /* De trás para a frente: a primeira candidata é a primeira da lista. */
  for (int32_t i = code->fn_count - 1; i >= 0; i--) {
    const PsxGenFn *f = &code->fns[i];
    for (uint32_t b = 0; b < f->blocks; b++) {
      uint32_t at = SLOT(code->blocks[f->block + b]);
      s_next[n] = (Next){i, s_first[at]};
      s_first[at] = n++;
      s_now[at] = s_table[at] = pick;
    }
    for (uint32_t k = 0; k < f->ranges; k++) {
      const PsxGenRange *r = &code->ranges[f->range + k];
      for (uint32_t w = 0; w < r->words; w++) s_page[((r->start & (PSX_RAM_SIZE - 1)) + w * 4u) >> PAGE_SHIFT] = 1;
    }
  }
  p->host.code_changed = changed;
  return true;
}

PsxBlockFn *psx_gen_table(void) { return s_table; }

int psx_gen_drop_hooks(Psx *p) {
  int n = 0;
  for (uint32_t i = 0; s_code && i < SLOTS; i++) {
    if (!s_table[i] || s_table[i] == pick || s_table[i] == s_now[i]) continue;
    if (s_now[i] == pick) choose(p, i);
    if (s_now[i]) continue;
    s_table[i] = NULL;
    n++;
  }
  return n;
}

void psx_gen_before_restore(Psx *p, const uint8_t *ram) {
  if (!s_code) return;
  uint8_t page[PAGES] = {0};
  bool any = false;
  for (uint32_t i = 0; i < PAGES; i++)
    if (s_page[i] && memcmp(p->ram + (i << PAGE_SHIFT), ram + (i << PAGE_SHIFT), 1u << PAGE_SHIFT) != 0) any = page[i] = 1;
  if (any) undo(page);
}

void psx_gen_reset(Psx *p) {
  if (s_code) changed(p, 0, PSX_RAM_SIZE);
}

int psx_gen_stale(const Psx *p, uint32_t *first) {
  int n = 0;
  for (int i = 0; i < s_live_n; i++) {
    const PsxGenFn *f = &s_code->fns[s_live[i]];
    if (!matches(p, f) && !n++ && first) *first = s_code->blocks[f->block];
  }
  return n;
}

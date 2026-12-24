/* Itens da fase no widescreen do X1: ver mmx1_items.h e "Itens da fase" em
 * docs/context/mmx1-widescreen.md. */
#include "mmx1_items.h"

#include <stddef.h>
#include <stdint.h>

#define RAM_MODE 0x00D1     /* 2 da seleção de fases em diante */
#define RAM_SUBMODE 0x00D2  /* com $D1 = 2: 0 seleção, 2 apresentação do chefe, 4 jogando */
#define RAM_STAGE_STATE 0x00D3 /* com $D2 = 4: 4 jogando, 8 chefe vencido, $0A saída da fase */
#define STAGE_EXIT 0x0A
#define RAM_STAGE 0x1F7A    /* fase atual: 0 introdução, 1-8 chefes (ordem das armas), 9+ Sigma */
#define RAM_UPGRADES 0x1F99 /* bits 0-3 armadura, 4-7 sub-tanques */
#define RAM_HEARTS 0x1F9C   /* um bit por coração */
#define RAM_BOSS_BAR 0x1F0E /* objeto do chefe com barra na tela (16 bits); 0 = nenhum */
#define RAM_CURSOR_X 0x0E6D /* cursor da seleção de fases (objeto em $0E68), 16 bits */
#define RAM_CURSOR_Y 0x0E70

/* Peça da armadura: bit em $1F99 (a ROM pega em $86D3D5 pelo índice da peça,
 * que sai da fase pela tabela em $86D362). */
#define ARMOR_HELMET 0x01
#define ARMOR_ARMS 0x02
#define ARMOR_BODY 0x04
#define ARMOR_LEGS 0x08

/* O que cada fase tem, conferido na lista de objetos de cada uma (fila 0: id
 * 11 coração e id 5 sub-tanque, com o bit em +$0B do objeto; fila 3: id 77
 * cápsula da armadura). */
typedef struct StageItems {
  uint8_t heart; /* bit em $1F9C */
  uint8_t tank;  /* bit em $1F99 (4-7); 0 = a fase não tem */
  uint8_t armor; /* bit em $1F99 (0-3); 0 = a fase não tem */
} StageItems;

static const StageItems k_stage[] = {
    {0x00, 0x00, 0},           /* 0 introdução */
    {0x80, 0x00, 0},           /* 1 Launch Octopus */
    {0x08, 0x00, ARMOR_BODY},  /* 2 Sting Chameleon */
    {0x02, 0x20, 0},           /* 3 Armored Armadillo */
    {0x10, 0x80, ARMOR_ARMS},  /* 4 Flame Mammoth */
    {0x04, 0x10, ARMOR_HELMET},/* 5 Storm Eagle */
    {0x40, 0x40, 0},           /* 6 Spark Mandrill */
    {0x20, 0x00, 0},           /* 7 Boomer Kuwanger */
    {0x01, 0x00, ARMOR_LEGS},  /* 8 Chill Penguin */
};
#define STAGE_COUNT ((int)(sizeof(k_stage) / sizeof(k_stage[0])))

/* Seleção de fases: posição do cursor em cada chefe. O $1E65 guarda a fase
 * escolhida, mas não muda quando o cursor vai para a porta do centro ou para
 * as caixas dos cantos (STAGE, MAP, SPEC, MEGA MAN). */
typedef struct CursorStage {
  uint8_t x, y, stage;
} CursorStage;

static const CursorStage k_cursor[] = {
    {104, 40, 1}, {152, 184, 2}, {56, 88, 3}, {200, 88, 4},
    {56, 136, 5}, {104, 184, 6}, {200, 136, 7}, {152, 40, 8},
};

static uint16_t ram16(const uint8_t *r, unsigned addr) { return (uint16_t)(r[addr] | (r[addr + 1] << 8)); }

/* Fase cujos itens aparecem agora, ou -1. */
static int shown_stage(const uint8_t *r) {
  if (r[RAM_MODE] != 2) return -1; /* título, menus, senha, demonstração */
  if (r[RAM_SUBMODE] == 0) {
    unsigned cx = ram16(r, RAM_CURSOR_X), cy = ram16(r, RAM_CURSOR_Y);
    for (size_t i = 0; i < sizeof(k_cursor) / sizeof(k_cursor[0]); i++)
      if (cx == k_cursor[i].x && cy == k_cursor[i].y) return k_cursor[i].stage;
    return -1;
  }
  if (r[RAM_SUBMODE] != 4) return -1;       /* apresentação do chefe, fim de fase */
  if (ram16(r, RAM_BOSS_BAR)) return -1;    /* a barra do chefe fica nesse lugar */
  if (r[RAM_STAGE_STATE] == STAGE_EXIT) return -1; /* teletransporte e tela da arma nova */
  return r[RAM_STAGE] < STAGE_COUNT ? r[RAM_STAGE] : -1;
}

int mmx1_items_missing(const uint8_t *ram, MmxItem out[MMX_ITEMS_MAX]) {
  int stage = shown_stage(ram);
  if (stage < 0) return 0;
  const StageItems *it = &k_stage[stage];
  int n = 0;
  if (it->heart && !(ram[RAM_HEARTS] & it->heart)) out[n++] = MMX_ITEM_HEART;
  if (it->tank && !(ram[RAM_UPGRADES] & it->tank)) out[n++] = MMX_ITEM_TANK;
  if (it->armor && !(ram[RAM_UPGRADES] & it->armor))
    out[n++] = it->armor == ARMOR_HELMET ? MMX_ITEM_HELMET
               : it->armor == ARMOR_ARMS ? MMX_ITEM_ARMS
               : it->armor == ARMOR_BODY ? MMX_ITEM_BODY
                                         : MMX_ITEM_LEGS;
  return n;
}

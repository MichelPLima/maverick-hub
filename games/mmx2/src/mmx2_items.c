/* Itens da fase no widescreen do X2: ver mmx2_items.h. */
#include "mmx2_items.h"

#include <stddef.h>

#define RAM_MODE 0x00D0        /* 2 da seleção de fases em diante */
#define RAM_SUBMODE 0x00D1     /* com $D0 = 2: 0 seleção, 4 jogando */
#define RAM_STAGE_STATE 0x00D2 /* com $D1 = 4: 4 jogando, 8 chefe vencido, $0A saída da fase */
#define STAGE_EXIT 0x0A
#define RAM_CURSOR 0x1E81   /* seleção de fases: chefe sob o cursor, linha de 9 bytes */
#define RAM_BOSS_BAR 0x1F1F /* objeto do chefe com barra na tela (16 bits); 0 = nenhum */
#define RAM_STAGE 0x1FAD    /* 0 introdução, 1-8 chefes, 9+ X-Hunters */
#define RAM_UPGRADES 0x1FD0 /* bits 0-3 armadura, 4-7 sub-tanques */
#define RAM_HEARTS 0x1FD3   /* um bit por coração, fora da ordem das fases */

/* O que cada fase tem, das listas de objetos da ROM. O coração (item $0B) e o
 * sub-tanque (item $05) levam no parâmetro o próprio bit de $1FD3 e $1FD0; a
 * peça da cápsula sai da fase ($29:932A: $06:D721 e $06:D7DF). A cápsula do
 * Shoryuken, na terceira fase dos X-Hunters, é segredo e não aparece. */
typedef struct StageItems {
  uint8_t heart; /* bit em $1FD3 */
  uint8_t tank;  /* bit em $1FD0 (4-7) */
  uint8_t armor; /* bit em $1FD0 (0-3) */
} StageItems;

static const StageItems k_stage[] = {
    {0x00, 0x00, 0x00}, /* 0 introdução */
    {0x01, 0x00, 0x04}, /* 1 Morph Moth: corpo */
    {0x80, 0x40, 0x00}, /* 2 Wire Sponge */
    {0x40, 0x80, 0x00}, /* 3 Bubble Crab */
    {0x02, 0x20, 0x00}, /* 4 Flame Stag */
    {0x08, 0x10, 0x00}, /* 5 Magna Centipede */
    {0x10, 0x00, 0x01}, /* 6 Crystal Snail: capacete */
    {0x04, 0x00, 0x08}, /* 7 Overdrive Ostrich: pernas */
    {0x20, 0x00, 0x02}, /* 8 Wheel Gator: braços */
};
#define STAGE_COUNT ((int)(sizeof(k_stage) / sizeof(k_stage[0])))

/* Fase de cada linha da seleção: os oito chefes, o quadro do centro (linha 2) e
 * a linha 7, que não é de chefe. */
static const int8_t k_cursor[] = {2, 1, -1, 4, 5, 7, 3, -1, 8, 6};
#define CURSOR_ROW 9

/* Fase cujos itens aparecem agora, ou -1. */
static int shown_stage(const uint8_t *r) {
  if (r[RAM_MODE] != 2) return -1; /* título, menus, senha, demonstração */
  if (r[RAM_SUBMODE] == 0) {
    int row = r[RAM_CURSOR] / CURSOR_ROW;
    return row < (int)sizeof(k_cursor) ? k_cursor[row] : -1;
  }
  if (r[RAM_SUBMODE] != 4) return -1;                   /* apresentação do chefe, cenas */
  if (r[RAM_BOSS_BAR] | r[RAM_BOSS_BAR + 1]) return -1; /* a barra do chefe fica nesse lugar */
  if (r[RAM_STAGE_STATE] == STAGE_EXIT) return -1;      /* teletransporte e tela da arma nova */
  return r[RAM_STAGE] < STAGE_COUNT ? r[RAM_STAGE] : -1;
}

int mmx2_items_missing(const uint8_t *ram, MmxItem out[MMX_ITEMS_MAX]) {
  static const MmxItem k_armor[4] = {MMX_ITEM_HELMET, MMX_ITEM_ARMS, MMX_ITEM_BODY, MMX_ITEM_LEGS};
  int stage = shown_stage(ram);
  if (stage <= 0) return 0;
  const StageItems *it = &k_stage[stage];
  uint8_t upgrades = ram[RAM_UPGRADES];
  int n = 0;
  if (!(ram[RAM_HEARTS] & it->heart)) out[n++] = MMX_ITEM_HEART;
  if (it->tank && !(upgrades & it->tank)) out[n++] = MMX_ITEM_TANK;
  for (int i = 0; i < 4; i++)
    if (it->armor == 1 << i && !(upgrades & it->armor)) out[n++] = k_armor[i];
  return n;
}

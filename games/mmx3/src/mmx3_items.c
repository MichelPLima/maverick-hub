/* Itens da fase no widescreen do X3: ver mmx3_items.h. */
#include "mmx3_items.h"

#include <stddef.h>

#define RAM_MODE 0x00D0        /* 2 da seleção de fases em diante */
#define RAM_SUBMODE 0x00D1     /* com $D0 = 2: 0 seleção, 4 jogando */
#define RAM_STAGE_STATE 0x00D2 /* com $D1 = 4: 4 jogando, 8 chefe vencido, $0A saída da fase */
#define STAGE_EXIT 0x0A
#define RAM_CURSOR 0x1E81      /* seleção de fases: chefe sob o cursor, linha de 9 bytes de $06:9C04 */
#define RAM_BOSS_BAR 0x1F1F    /* objeto do chefe com barra na tela (16 bits); 0 = nenhum */
#define RAM_STAGE 0x1FAE       /* 0 introdução, 1-8 chefes, 9+ Vile e laboratório do Doppler */
#define RAM_UPGRADES 0x1FD1    /* bits 0-3 armadura, 4-7 sub-tanques */
#define RAM_HEARTS 0x1FD4      /* um bit por coração, na ordem das fases */
#define RAM_PARTS 0x1FD7       /* bits 0-3 Ride Armors, 4-7 chips */

/* O que cada fase tem, das rotinas com que o próprio jogo conta o que falta na
 * seleção de fases ($03:85D2 corações, $03:862F sub-tanques e Ride Armors,
 * $03:868C cápsulas). A cápsula é uma peça da armadura (bit em $1FD1) ou um
 * chip (bit em $1FD7). */
typedef struct StageItems {
  uint8_t tank;  /* bit em $1FD1 (4-7) */
  uint8_t ride;  /* bit em $1FD7 (0-3) */
  uint8_t armor; /* bit em $1FD1 (0-3) */
  uint8_t chip;  /* bit em $1FD7 (4-7) */
} StageItems;

static const StageItems k_stage[] = {
    {0x00, 0x00, 0x00, 0x00}, /* 0 introdução */
    {0x00, 0x01, 0x00, 0x10}, /* 1 Blast Hornet: Chimera, chip do capacete */
    {0x10, 0x00, 0x08, 0x00}, /* 2 Blizzard Buffalo: pernas */
    {0x00, 0x08, 0x00, 0x20}, /* 3 Gravity Beetle: Frog, chip dos braços */
    {0x00, 0x02, 0x00, 0x80}, /* 4 Toxic Seahorse: Kangaroo, chip das pernas */
    {0x20, 0x00, 0x04, 0x00}, /* 5 Volt Catfish: corpo */
    {0x00, 0x04, 0x00, 0x40}, /* 6 Crush Crawfish: Hawk, chip do corpo */
    {0x40, 0x00, 0x01, 0x00}, /* 7 Tunnel Rhino: capacete */
    {0x80, 0x00, 0x02, 0x00}, /* 8 Neon Tiger: braços */
};
#define STAGE_COUNT ((int)(sizeof(k_stage) / sizeof(k_stage[0])))
#define CHIPS 0xF0

/* Fase de cada linha da seleção: a tabela da ROM tem os oito chefes, a porta do
 * centro (linha 2) e a do laboratório (linha 7). */
static const int8_t k_cursor[] = {1, 2, -1, 3, 4, 5, 6, -1, 7, 8};
#define CURSOR_ROW 9

/* Fase cujos itens aparecem agora, ou -1. */
static int shown_stage(const uint8_t *r) {
  if (r[RAM_MODE] != 2) return -1; /* título, menus, senha, demonstração */
  if (r[RAM_SUBMODE] == 0) {
    int row = r[RAM_CURSOR] / CURSOR_ROW;
    return row < (int)sizeof(k_cursor) ? k_cursor[row] : -1;
  }
  if (r[RAM_SUBMODE] != 4) return -1;                      /* apresentação do chefe, cenas */
  if (r[RAM_BOSS_BAR] | r[RAM_BOSS_BAR + 1]) return -1;    /* a barra do chefe fica nesse lugar */
  if (r[RAM_STAGE_STATE] == STAGE_EXIT) return -1;         /* teletransporte e tela da arma nova */
  return r[RAM_STAGE] < STAGE_COUNT ? r[RAM_STAGE] : -1;
}

int mmx3_items_missing(const uint8_t *ram, MmxItem out[MMX_ITEMS_MAX]) {
  static const MmxItem k_armor[4] = {MMX_ITEM_HELMET, MMX_ITEM_ARMS, MMX_ITEM_BODY, MMX_ITEM_LEGS};
  int stage = shown_stage(ram);
  if (stage <= 0) return 0;
  const StageItems *it = &k_stage[stage];
  uint8_t upgrades = ram[RAM_UPGRADES], parts = ram[RAM_PARTS];
  int n = 0;
  if (!(ram[RAM_HEARTS] & (1 << (stage - 1)))) out[n++] = MMX_ITEM_HEART;
  if (it->tank && !(upgrades & it->tank)) out[n++] = MMX_ITEM_TANK;
  if (it->ride && !(parts & it->ride)) out[n++] = MMX_ITEM_RIDE;
  for (int i = 0; i < 4; i++)
    if (it->armor == 1 << i && !(upgrades & it->armor)) out[n++] = k_armor[i];
  /* Só se leva um chip: com qualquer um, os outros não podem mais ser pegos. */
  if (it->chip && !(parts & CHIPS)) out[n++] = MMX_ITEM_CHIP;
  return n;
}

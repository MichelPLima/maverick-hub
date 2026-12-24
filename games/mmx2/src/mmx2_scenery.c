/* Cenário que brilha no X2: ver mmx2_scenery.h. */
#include "mmx2_scenery.h"

#include "mmx_cx4_sprites.h"
#include "mmx_glow.h"

#define RAM_STAGE 0x1FAD
#define ENEMY_FIRST 0x0D18 /* inimigos: 15 x $40 */
#define ENEMY_END 0x10D8
#define OBJ_TYPE 0x0A
#define TYPE_SIGMA_LINES 94 /* a última forma do Sigma, em linhas (Cx4, no BG3) */

/* "Fase" das entradas que só valem com o Sigma em linhas na tela: os diálogos
 * da fase, também no BG3, usam as mesmas posições da paleta. */
#define STAGE_SIGMA_LINES 0xFE

/* Levantado com MMX_PPU_DUMP (arquivo .maps) nas doze fases, por ponto de
 * retorno e nos trechos entre eles. */
static const MmxEmissive k_catalog[] = {
    /* Morph Moth: o tubo aceso do casulo, no meio da fase */
    {1, 1, 0x47, 0x47, 60, 60},
    /* Wire Sponge: as luzinhas vermelhas da sala do chefe */
    {2, 2, 0x71, 0x71, 255, 60},
    /* Bubble Crab: as lâmpadas do prédio no fundo do mar */
    {3, 1, 0x4A, 0x4A, 220, 40},
    {3, 1, 0x4D, 0x4E, 255, 90},
    {3, 1, 0x5C, 0x5C, 220, 50},
    {3, 1, 0x47, 0x47, 200, 40},
    /* Bubble Crab: as luzes da cidade e das plantas do fundo */
    {3, 2, 0x62, 0x63, 90, 0},
    {3, 2, 0x6E, 0x6E, 200, 0},
    /* Flame Stag: a lava que sobe e o reflexo dela nos canos */
    {4, 2, 0x68, 0x69, 150, 255},
    {4, 2, 0x6D, 0x6D, 150, 255},
    /* Magna Centipede: a luz azul que corre nos trilhos e as lâmpadas do piso */
    {5, 1, 0x19, 0x1B, 170, 40},
    {5, 1, 0x1C, 0x1D, 230, 50},
    /* Crystal Snail: os cristais azuis das paredes */
    {6, 1, 0x3D, 0x3E, 150, 90},
    /* Crystal Snail: os tubos de luz da entrada do chefe */
    {6, 1, 0x45, 0x46, 130, 90},
    /* Crystal Snail: as luzinhas do túnel, ao fundo */
    {6, 2, 0x7C, 0x7C, 230, 0},
    /* Overdrive Ostrich: as lâmpadas do teto da base */
    {7, 1, 0x38, 0x39, 200, 130},
    /* Wheel Gator: as lâmpadas do teto */
    {8, 1, 0x41, 0x42, 200, 110},
    /* Wheel Gator: o olho do dinossauro */
    {8, 1, 0x31, 0x31, 130, 120},
    {8, 1, 0x38, 0x39, 90, 90},
    /* X-Hunters 2: as luzes das torres ao fundo */
    {10, 2, 0x54, 0x57, 210, 60},
    /* X-Hunters 4: a base das cápsulas da revanche */
    {12, 1, 0x39, 0x3A, 170, 90},
    /* O Sigma em linhas, e a luz azul das paredes da sala */
    {STAGE_SIGMA_LINES, 1, 0x19, 0x1B, 170, 40},
    {STAGE_SIGMA_LINES, 3, 0x01, 0x03, 220, 110},
};

static bool sigma_lines(const uint8_t *ram) {
  for (int obj = ENEMY_FIRST; obj < ENEMY_END; obj += 0x40)
    if (ram[obj] && ram[obj + OBJ_TYPE] == TYPE_SIGMA_LINES) return true;
  return false;
}

bool mmx2_scenery_tables(const uint8_t *ram, uint8_t glow[5][256], uint8_t emit[5][256]) {
  if (!ram || !mmx_cx4_playing(ram)) return false;
  uint8_t stage = sigma_lines(ram) ? STAGE_SIGMA_LINES : ram[RAM_STAGE];
  return mmx_glow_scenery_tables(k_catalog, (int)(sizeof(k_catalog) / sizeof(k_catalog[0])), stage, glow, emit);
}

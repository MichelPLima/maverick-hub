/* Cenário que brilha: ver mmx1_scenery.h. */
#include "mmx1_scenery.h"

#include "mmx_glow.h"

#define RAM_MODE 0x00D1    /* 2 da seleção de fases em diante, 128 demonstração */
#define RAM_SUBMODE 0x00D2 /* com $D1 = 2: 4 jogando */
#define RAM_STAGE 0x1F7A   /* fase: 0 introdução, 1 a 8 os chefes (ordem de mmx1_items.c) */
/* Tela de pausa (armas) por cima da fase: ela usa os mesmos índices da
 * CGRAM no BG1, e no Flame Mammoth os ícones das armas brilhavam como a lava
 * (relato do Odin, 18/12/2026). */
#define RAM_MENU 0x1F24

/* Levantado com MMX_PPU_DUMP (arquivo .maps) e capturas de cada trecho:
 * docs/context/mmx1-brilho.md, "Cenário que brilha". */
static const MmxEmissive k_catalog[] = {
    /* Flame Mammoth: lava das valas (paleta 5 do BG1, a cor anda) */
    {4, 1, 0x57, 0x5A, 150, 255},
    /* Flame Mammoth: faixas de luz azuis das plataformas e dos trilhos */
    {4, 1, 0x5B, 0x5E, 255, 60},
    /* Armored Armadillo: a luz no fim do túnel da sala do chefe (só ela usa
     * a cor nas partes conferidas da fase) */
    {3, 1, 0x51, 0x51, 110, 170},
    /* Spark Mandrill: o miolo branco dos fios de alta tensão (as faíscas que
     * correm neles são objetos) */
    {6, 1, 0x21, 0x22, 130, 50},
};

bool mmx1_scenery_tables(const uint8_t *ram, uint8_t glow[5][256], uint8_t emit[5][256]) {
  if (!ram || ram[RAM_MODE] != 2 || ram[RAM_SUBMODE] != 4 || ram[RAM_MENU]) return false;
  return mmx_glow_scenery_tables(k_catalog, (int)(sizeof(k_catalog) / sizeof(k_catalog[0])), ram[RAM_STAGE], glow, emit);
}

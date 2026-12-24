/* Cenário que brilha no X3: ver mmx3_scenery.h. */
#include "mmx3_scenery.h"

#include "mmx_cx4_sprites.h"
#include "mmx_glow.h"

#define RAM_STAGE 0x1FAE

/* Levantado com MMX_PPU_DUMP (arquivo .maps) nas quinze fases. As cores foram
 * conferidas em outros trechos da mesma fase: nenhuma pinta metal ou parede. */
static const MmxEmissive k_catalog[] = {
    /* Toxic Seahorse: as lâmpadas amarelas das prateleiras do esgoto */
    {4, 1, 0x5E, 0x5F, 255, 90},
    /* Volt Catfish: as fileiras de lâmpadas dos cilindros vermelhos */
    {5, 1, 0x5F, 0x5F, 200, 40},
    /* Doppler 1: o miolo das lâmpadas redondas do chão e do teto */
    {10, 1, 0x41, 0x41, 130, 130},
    /* Última fase: a lava que sobe na fuga (a cor anda) */
    {13, 2, 0x71, 0x77, 150, 255},
    /* Última fase: o Sigma em aramado verde (os textos do BG3 usam outras cores) */
    {13, 3, 0x01, 0x03, 220, 110},
};

bool mmx3_scenery_tables(const uint8_t *ram, uint8_t glow[5][256], uint8_t emit[5][256]) {
  if (!ram || !mmx_cx4_playing(ram)) return false;
  return mmx_glow_scenery_tables(k_catalog, (int)(sizeof(k_catalog) / sizeof(k_catalog[0])), ram[RAM_STAGE], glow, emit);
}

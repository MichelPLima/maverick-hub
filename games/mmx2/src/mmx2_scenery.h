/* Cenário que brilha no X2: catálogo, por fase, das cores do cenário que são
 * luz (lava, lâmpadas, cristais). Ver docs/context/mmx1-brilho.md, "Cenário
 * que brilha", e docs/context/mmx2-motor.md. */
#ifndef MMX2_SCENERY_H
#define MMX2_SCENERY_H

#include <stdbool.h>
#include <stdint.h>

/* Para MmxGlowGame.scenery (mmx_glow.h). */
bool mmx2_scenery_tables(const uint8_t *ram, uint8_t glow[5][256], uint8_t emit[5][256]);

#endif

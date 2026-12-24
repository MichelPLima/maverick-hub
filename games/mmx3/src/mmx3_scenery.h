/* Cenário que brilha no X3: catálogo, por fase, das cores do cenário que são
 * luz (lava, lâmpadas). Ver docs/context/mmx1-brilho.md, "Cenário que brilha",
 * e docs/context/mmx3-motor.md. */
#ifndef MMX3_SCENERY_H
#define MMX3_SCENERY_H

#include <stdbool.h>
#include <stdint.h>

/* Para MmxGlowGame.scenery (mmx_glow.h). */
bool mmx3_scenery_tables(const uint8_t *ram, uint8_t glow[5][256], uint8_t emit[5][256]);

#endif

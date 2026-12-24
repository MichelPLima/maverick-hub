/* Ganchos do desenho de sprites do X2 para games/common/mmx_sprites, e o
 * "jogando" usado pelo 120 fps e pelos aprimoramentos visuais. */
#ifndef MMX2_SPRITES_H
#define MMX2_SPRITES_H

#include <stdbool.h>
#include <stdint.h>

/* Ganchos na CPU e no programa do Cx4. */
void mmx2_sprites_init(void);
/* O jogo recomeçou (hub, carregar jogo salvo ou estado). */
void mmx2_sprites_reset(void);
/* Numa fase (ou na demonstração), sem a tela de pausa por cima. */
bool mmx2_playing(const uint8_t *ram);

#endif

/* Ganchos do desenho de sprites do X1 para games/common/mmx_sprites, e o
 * "jogando" usado pelo 120 fps e pelos aprimoramentos visuais. */
#ifndef MMX1_SPRITES_H
#define MMX1_SPRITES_H

#include <stdbool.h>
#include <stdint.h>

void mmx1_sprites_init(void);
/* O jogo recomeçou (hub, carregar jogo salvo ou estado). */
void mmx1_sprites_reset(void);
/* Numa fase (ou na demonstração), sem a tela de pausa por cima. */
bool mmx1_playing(const uint8_t *ram);

#endif

/* Movimento dos sprites para o quadro do meio do 120 fps.
 *
 * O X1 grava cada pose do X nos mesmos tiles da VRAM; o casamento pelo
 * desenho da PPU juntava partes diferentes do corpo e o X saía embaralhado no
 * quadro do meio. Aqui os ganchos da rotina de desenho dos objetos ($80D6A7)
 * dizem de qual objeto é cada entrada do OAM, e a RAM diz quanto o objeto
 * andou na tela: todas as peças andam juntas (ppu_interp_set_motion). Só lê o
 * jogo; a imagem dos quadros normais não muda. */
#ifndef MMX1_MOTION_H
#define MMX1_MOTION_H

#include <stdbool.h>

void mmx1_motion_init(void);
/* Ligado junto com o 120 fps. */
void mmx1_motion_set(bool on);
/* O jogo recomeçou (hub, carregar jogo salvo ou estado). */
void mmx1_motion_reset(void);

#endif

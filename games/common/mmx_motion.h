/* Movimento dos sprites para o quadro do meio do 120 fps (X1, X2 e X3).
 *
 * Os jogos gravam cada pose do X nos mesmos tiles da VRAM; o casamento pelo
 * desenho da PPU juntava partes diferentes do corpo e o X saía embaralhado no
 * quadro do meio. Aqui mmx_sprites diz de qual objeto é cada entrada do OAM e
 * quanto o objeto andou na tela: todas as peças andam juntas
 * (ppu_interp_set_motion). Só lê o jogo; a imagem dos quadros normais não
 * muda. Ver docs/context/mmx1-120fps.md. */
#ifndef MMX_MOTION_H
#define MMX_MOTION_H

#include <stdbool.h>
#include <stdint.h>

/* playing: numa fase, sem a tela de pausa (fora disso, sem dica). */
void mmx_motion_init(bool (*playing)(const uint8_t *ram));
/* Ligado junto com o 120 fps. */
void mmx_motion_set(bool on);
/* O jogo recomeçou (hub, carregar jogo salvo ou estado). */
void mmx_motion_reset(void);

#endif

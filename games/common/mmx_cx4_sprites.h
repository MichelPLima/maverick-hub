/*
 * Desenho de sprites do X2 e do X3, que passa pelo Cx4: os ganchos na CPU e no
 * programa do chip. O programa é o mesmo nos dois jogos (na ROM, em $02:8000);
 * só muda a rotina da CPU que enche a lista. Detalhes em
 * docs/context/mmx2-motor.md, "Sprites".
 *
 * Duas partes, com vidas separadas:
 *   - o dono de cada entrada do OAM, para games/common/mmx_sprites (120 fps e
 *     aprimoramentos visuais);
 *   - o recorte das peças em x do widescreen (o chip recorta em y, mas não em
 *     x).
 */
#ifndef MMX_CX4_SPRITES_H
#define MMX_CX4_SPRITES_H

#include <stdbool.h>
#include <stdint.h>

/* hook_list_object: entrada da rotina que põe o objeto X na lista do chip
 * ($00:D42A no X2). Chamar depois de cx4_hooks_clear. */
void mmx_cx4_sprites_init(uint32_t hook_list_object);
/* O jogo recomeçou (hub, carregar jogo salvo ou estado). */
void mmx_cx4_sprites_reset(void);

/* O recorte do widescreen. */
void mmx_cx4_clip_init(uint32_t hook_list_object);
void mmx_cx4_clip_reset(void);

/* Numa fase (ou na demonstração), sem a tela de pausa por cima. Os endereços
 * são os mesmos nos dois jogos. */
bool mmx_cx4_playing(const uint8_t *ram);

#endif

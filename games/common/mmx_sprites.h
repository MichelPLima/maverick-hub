/*
 * De que objeto do jogo é cada entrada do OAM (X1, X2 e X3).
 *
 * Quem sabe disso é a rotina de desenho dos sprites de cada jogo: os ganchos
 * dela (mmx1_sprites.c, mmx_cx4_sprites.c) guardam aqui, para cada entrada do
 * OAM sombra, o objeto, a posição dele na tela no momento do desenho e o
 * conteúdo da entrada (assinatura). O 120 fps (mmx_motion) e os
 * aprimoramentos visuais (mmx_glow) consultam com o OAM que a PPU recebeu.
 *
 * Duas gerações: o jogo pode desenhar o quadro seguinte ainda dentro do
 * vblank (sempre, com "Sem lentidão"), antes de a PPU começar o quadro que
 * recebeu; vale a que bate com o OAM da PPU. Só lê o jogo.
 */
#ifndef MMX_SPRITES_H
#define MMX_SPRITES_H

#include <stdbool.h>
#include <stdint.h>

/* Campos iguais em todos os objetos dos três jogos. */
#define MMX_OBJ_ALIVE 0x00
#define MMX_OBJ_X 0x05 /* no mapa, 16 bits */
#define MMX_OBJ_Y 0x08
#define MMX_OBJ_TYPE 0x0A

typedef struct MmxSprite {
  uint16_t obj;  /* endereço do objeto; 0 = nenhum (HUD) */
  uint32_t sig;  /* x | y << 8 | tile << 16 | atributos << 24 */
  int16_t x, y;  /* do objeto na tela, no desenho */
  uint8_t type;  /* +$0A */
  uint8_t tag;   /* categoria (mmx_sprites_set_tagger) */
} MmxSprite;

/* Quem está usando: sem ninguém, os ganchos não fazem nada. */
enum { MMX_SPRITES_MOTION = 1, MMX_SPRITES_GLOW = 2 };
void mmx_sprites_use(int user, bool on);
bool mmx_sprites_active(void);
/* A categoria de um objeto, perguntada no desenho dele. NULL: sempre 0. */
void mmx_sprites_set_tagger(uint8_t (*tag)(uint16_t obj, const uint8_t *ram));
void mmx_sprites_reset(void);

/* Dos ganchos do jogo: o objeto obj, na posição (x, y) da tela, desenhou as
 * entradas first a end - 1 do OAM sombra (oam, 4 bytes por entrada). */
void mmx_sprites_drawn(int first, int end, const uint8_t *oam, uint16_t obj, int x, int y, uint8_t type,
                       uint8_t tag);
/* A categoria pelo tagger. */
uint8_t mmx_sprites_tag(uint16_t obj);

/* O dono da entrada do OAM da PPU com esse conteúdo, ou NULL. */
const MmxSprite *mmx_sprites_find(int entry, uint32_t sig);

#endif

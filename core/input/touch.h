/*
 * Controles de toque: um controle de SNES desenhado por cima da tela
 * (direcional à esquerda, A B X Y à direita, L e R em cima, Select e Start
 * embaixo, botão de menu no meio do topo). Num jogo de PlayStation, os mesmos
 * lugares têm os símbolos dele, e L2 e R2 ficam ao lado de L1 e R1.
 *
 * Opção input.touch:
 *   auto (padrão): aparece no Android e some quando um gamepad ou o teclado é
 *                  usado; volta no próximo toque. No desktop, só aparece
 *                  depois de um toque.
 *   on:  sempre visível.
 *   off: nunca no jogo, que ignora os toques; no hub e nos menus, como auto.
 *
 * Contextos: no jogo, os botões vão para o SNES (touch_snes_buttons). Nos
 * menus, o direcional e A/B viram ações de navegação, e um toque fora do
 * controle vira INPUT_ACTION_POINTER (o menu acha o item tocado). Na tela inicial do hub
 * não há controle: um toque vira INPUT_ACTION_POINTER, com a posição em
 * touch_pointer.
 */
#ifndef MMX_CORE_TOUCH_H
#define MMX_CORE_TOUCH_H

#include <stdbool.h>
#include <stdint.h>

#include "input/input.h"
#include "options/options.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum TouchContext {
  TOUCH_CONTEXT_HUB,  /* toques soltos (INPUT_ACTION_POINTER) */
  TOUCH_CONTEXT_GAME, /* controle do SNES */
  TOUCH_CONTEXT_MENU, /* controle navegando no menu */
} TouchContext;

/* Lê input.touch. Pode ser chamado de novo quando a opção muda. */
void touch_init(const Options *o);
void touch_set_context(TouchContext c);

/* Trata um SDL_Event (ponteiro opaco). Devolve true se o evento era de toque
 * (ou de algo que muda a visibilidade e não deve seguir adiante); a ação
 * gerada, se houver, vai em *action. fb_w/fb_h: tamanho do framebuffer. */
bool touch_handle_event(const void *sdl_event, int fb_w, int fb_h, InputAction *action);

/* Botões do SNES apertados pelo toque agora. */
uint16_t touch_snes_buttons(void);

/* Controle de PlayStation. L2 e R2 (INPUT_BIND_L2 e R2) valem pelo que
 * touch_snes_buttons leu por último. */
void touch_set_psx(bool psx);
bool touch_bind_down(int bind);

/* Botão da roda de armas (só com a roda ligada): arrastar o dedo a partir dele
 * é o analógico direito (-1 a 1, y para baixo; 0, 0 sem dedo). */
void touch_set_wheel(bool on);
void touch_wheel_stick(float *x, float *y);

/* Botão de rebobinar (só com a opção ligada): vale enquanto o dedo segura. */
void touch_set_rewind(bool on);
bool touch_rewind(void);

/* O controle está na tela. */
bool touch_visible(void);
/* Até onde o botão de menu ocupa o alto da tela (0 sem ele), em pixels do
 * framebuffer: os avisos do alto ficam abaixo. */
float touch_menu_bottom(void);
/* O último uso foi pelo toque (para os textos de ajuda). */
bool touch_used(void);

/* Posição do último toque solto (INPUT_ACTION_POINTER), em pixels do
 * framebuffer. */
void touch_pointer(float *x, float *y);

/* Desenha o controle (se visível) nas camadas do vídeo. */
void touch_draw(int fb_w, int fb_h);

#ifdef __cplusplus
}
#endif

#endif

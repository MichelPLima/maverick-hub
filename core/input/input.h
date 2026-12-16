/*
 * Entrada do hub: teclado e gamepad para os 12 botões do SNES, mais as ações
 * do hub (menu, tela cheia, captura).
 *
 * Os mapeamentos vêm das opções:
 *   input.kb.<BOTÃO>  = nome da tecla no SDL ("Z", "Return", "Left Shift")
 *   input.pad.<BOTÃO> = nome do botão do gamepad no SDL ("a", "start",
 *                       "leftshoulder", "dpup")
 * em que <BOTÃO> é B Y SELECT START UP DOWN LEFT RIGHT A X L R. No gamepad, a
 * posição vale mais que o nome: o botão de baixo (A no Xbox) é o B do SNES,
 * como no controle original.
 */
#ifndef MMX_CORE_INPUT_H
#define MMX_CORE_INPUT_H

#include <stdbool.h>
#include <stdint.h>

#include "options/options.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Bits na ordem do LakeSnes (snes_setButtonState). */
enum {
  SNES_B, SNES_Y, SNES_SELECT, SNES_START, SNES_UP, SNES_DOWN, SNES_LEFT, SNES_RIGHT,
  SNES_A, SNES_X, SNES_L, SNES_R, SNES_BUTTON_COUNT
};

extern const char *const snes_button_names[SNES_BUTTON_COUNT];

typedef enum InputAction {
  INPUT_ACTION_NONE,
  INPUT_ACTION_MENU,       /* Esc, F1 ou o botão guide do gamepad */
  INPUT_ACTION_FULLSCREEN, /* F11 ou Alt+Enter */
  INPUT_ACTION_SCREENSHOT, /* F12 */
  INPUT_ACTION_QUIT,       /* janela fechada */
  INPUT_ACTION_NEXT_FILTER, /* F2 (atalho de desenvolvimento) */
  INPUT_ACTION_NEXT_ASPECT, /* F3 (atalho de desenvolvimento) */
  INPUT_ACTION_DROP_FILE,   /* arquivo arrastado para a janela (host_dropped_file) */
  /* Navegação dos menus (também chegam pelo gamepad). */
  INPUT_ACTION_UP,
  INPUT_ACTION_DOWN,
  INPUT_ACTION_LEFT,
  INPUT_ACTION_RIGHT,
  INPUT_ACTION_ACCEPT,
  INPUT_ACTION_BACK,
  INPUT_ACTION_POINTER, /* toque solto na tela inicial (touch_pointer) */
  INPUT_ACTION_PAUSE,   /* o app foi para o fundo (Android): abre o menu, não fecha */
  INPUT_ACTION_OPTIONS, /* Tab ou o botão de cima do gamepad (Y no Xbox): opções do jogo no hub */
  INPUT_ACTION_SAVE_STATE, /* F5 */
  INPUT_ACTION_LOAD_STATE, /* F8 */
} InputAction;

void hub_input_init(const Options *o);
void hub_input_shutdown(void);

/* Trata um SDL_Event (passado como ponteiro opaco para não puxar o SDL aqui)
 * e devolve a ação do hub que ele gerou, se houver. */
InputAction hub_input_handle_event(const void *sdl_event);

/* Botões do SNES apertados agora (bit i = botão i). */
uint16_t hub_input_snes_buttons(void);

/* O último aperto veio de um controle (e não do teclado): as telas mostram as
 * dicas com os botões do controle. */
bool hub_input_pad_used(void);

#ifdef __cplusplus
}
#endif

#endif

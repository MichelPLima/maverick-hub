/*
 * Entrada do hub: teclado e gamepad para os 12 botões do SNES, mais as ações
 * do hub (menu, tela cheia, captura).
 *
 * Os mapeamentos vêm das opções:
 *   input.kb.<BOTÃO>  = nome da tecla no SDL ("Z", "Return", "Left Shift")
 *   input.pad.<BOTÃO> = nome do botão do gamepad no SDL ("a", "start",
 *                       "leftshoulder", "dpup")
 * em que <BOTÃO> é B Y SELECT START UP DOWN LEFT RIGHT A X L R, REWIND
 * (rebobinar), ou L2 e R2 (só no PlayStation). No gamepad, a posição vale mais que o nome: o botão de baixo (A
 * no Xbox) é o B do SNES, como no controle original; "lefttrigger" e
 * "righttrigger" são os gatilhos. A tela "Botões" (core/ui/remap) grava essas
 * chaves.
 *
 * O analógico direito é da roda de armas (hub_input_right_stick); com ela
 * desligada, vai para o jogo de PlayStation que o usa.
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

/* O que dá para mapear: os botões do SNES e os do hub. */
enum { INPUT_BIND_REWIND = SNES_BUTTON_COUNT, INPUT_BIND_L2, INPUT_BIND_R2, INPUT_BIND_COUNT };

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
  INPUT_ACTION_PROFILE,    /* M ou o botão da esquerda do gamepad (X no Xbox): Original / Remaster no hub */
  INPUT_ACTION_CAPTURED,   /* hub_input_capture: apertaram (hub_input_captured) */
  INPUT_ACTION_CAPTURE_CANCEL,
  INPUT_ACTION_SUBTANK,    /* T: usa um sub-tanque */
  /* Teclas 0 a 9: buster (0) e armas da roda. */
  INPUT_ACTION_WEAPON_0,
  INPUT_ACTION_WEAPON_9 = INPUT_ACTION_WEAPON_0 + 9,
} InputAction;

void hub_input_init(const Options *o);
void hub_input_shutdown(void);
/* Relê os mapeamentos (a tela "Botões" mudou um). */
void hub_input_load_bindings(const Options *o);

/* Trata um SDL_Event (passado como ponteiro opaco para não puxar o SDL aqui)
 * e devolve a ação do hub que ele gerou, se houver. */
InputAction hub_input_handle_event(const void *sdl_event);

/* Botões do SNES apertados agora (bit i = botão i). */
uint16_t hub_input_snes_buttons(void);

/* Rebobinar apertado. */
bool hub_input_rewind(void);
/* Um mapeamento qualquer apertado (INPUT_BIND_L2...). */
bool hub_input_bind_down(int bind);

/* Analógico direito, de -1 a 1 (y para baixo), do controle que mais o empurra
 * ou do botão da roda no controle de toque. */
void hub_input_right_stick(float *x, float *y);
/* O analógico direito apertado (R3), se ele não está mapeado para outra coisa. */
bool hub_input_right_stick_click(void);

/* Mapear um botão: com pad, o próximo botão de controle; sem, a próxima tecla
 * vira INPUT_ACTION_CAPTURED, com o nome para as opções em hub_input_captured.
 * Esc cancela (INPUT_ACTION_CAPTURE_CANCEL). */
void hub_input_capture(bool pad);
void hub_input_capture_stop(void);
const char *hub_input_captured(void);
/* Chave da opção ("input.pad.B") e o nome do que está mapeado, para a tela. */
void hub_input_bind_key(int bind, bool pad, char *key, int n);
void hub_input_bind_label(int bind, bool pad, char *text, int n);
/* Nome gravado do mapeamento atual ("a", "Return") e o padrão. */
const char *hub_input_bind_value(int bind, bool pad);
const char *hub_input_bind_default(int bind, bool pad);

/* Vibra o controle em uso: força de 0 a 1 nos motores grave e agudo. No
 * Android, sem motor no controle, vibra o aparelho. */
void hub_input_rumble(float low, float high, int ms);

/* O último aperto veio de um controle (e não do teclado): as telas mostram as
 * dicas com os botões do controle. */
bool hub_input_pad_used(void);

#ifdef __cplusplus
}
#endif

#endif

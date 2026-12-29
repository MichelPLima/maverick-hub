/*
 * A pergunta do começo de uma partida quando há um jogo salvo (salvamento
 * automático ligado): carregar o salvamento ou começar do início.
 */
#ifndef MMX_CORE_APP_SAVED_GAME_H
#define MMX_CORE_APP_SAVED_GAME_H

#include "app/frontend.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum SavedAnswer { SAVED_NEW, SAVED_LOAD, SAVED_QUIT } SavedAnswer;

/* Mostra a pergunta e espera. summary: o que o arquivo guarda. behind desenha
 * o que fica atrás (o hub); pode ser NULL. Voltar (B, Esc) começa do início,
 * que não apaga nada. */
SavedAnswer saved_game_ask(Frontend *fe, const char *summary, void (*behind)(Frontend *fe, int fb_w, int fb_h));

#ifdef __cplusplus
}
#endif

#endif

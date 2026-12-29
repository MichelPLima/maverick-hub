/*
 * As perguntas do salvamento automático: no começo de uma partida, carregar o
 * jogo salvo ou começar do início; no menu, qual carregar, quando há mais de
 * um.
 */
#ifndef MMX_CORE_APP_SAVED_GAME_H
#define MMX_CORE_APP_SAVED_GAME_H

#include "app/frontend.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SAVED_GAME_MAX 4

typedef struct SavedGame {
  int id;             /* o que saved_game_ask devolve, de 0 em diante */
  char label[64];     /* "Carregar jogo salvo" */
  char summary[160];  /* o que o arquivo guarda, no idioma atual */
} SavedGame;

enum { SAVED_NONE = -1, SAVED_QUIT = -2 };

/* Mostra a pergunta e espera. starting: no começo da partida (com "Começar do
 * início" no lugar de "Voltar"). behind desenha o que fica atrás; pode ser
 * NULL. Devolve o id, SAVED_NONE (começar do início ou voltar, que não apaga
 * nada) ou SAVED_QUIT (fecharam o programa). */
int saved_game_ask(Frontend *fe, const SavedGame *saves, int count, bool starting,
                   void (*behind)(Frontend *fe, int fb_w, int fb_h));

#ifdef __cplusplus
}
#endif

#endif

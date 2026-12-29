/*
 * Telas do treino de chefes, comuns aos consoles: a escolha da luta, o
 * resultado, a preparação e o relógio. Levar o jogo até o chefe é com o laço
 * de cada console (backends/snes/app/snes_training, backends/psx/app/psx_training).
 */
#ifndef MMX_CORE_APP_TRAINING_UI_H
#define MMX_CORE_APP_TRAINING_UI_H

#include <stdbool.h>

#include "app/frontend.h"

#ifdef __cplusplus
extern "C" {
#endif

#define TRAINING_MAX_CHARACTERS 2

/* O que um jogo oferece. As listas terminam em NULL. */
typedef struct TrainingInfo {
  const char *id; /* as opções são "<id>.training.*" */
  double frame_rate;
  const char *const *bosses;
  const char *const *characters; /* NULL: um só, sem o item */
  const char *const *weapons[TRAINING_MAX_CHARACTERS];     /* por personagem; NULL: não escolhe */
  const char *const *gear_labels[TRAINING_MAX_CHARACTERS]; /* full e none; NULL: os textos comuns */
} TrainingInfo;

typedef struct TrainingChoice {
  int boss, character, weapon;
  bool full; /* armadura e corações */
} TrainingChoice;

/* Telas do menu, de FE_SCREEN_APP em diante. */
enum { TRAINING_SCREEN_CHOICE = FE_SCREEN_APP, TRAINING_SCREEN_RESULT };

/* A luta escolhida nas opções. */
TrainingChoice training_ui_choice(const Options *o, const TrainingInfo *t);
const char *training_gear_name(bool full); /* "full" ou "none", para o log */

/* A escolha do chefe. t precisa continuar válido. */
void training_ui_open(Frontend *fe, const TrainingInfo *t);
/* Depois da vitória: o tempo, o recorde do chefe (que é gravado) e o que
 * fazer. */
void training_ui_open_result(Frontend *fe, const TrainingInfo *t, const TrainingChoice *c, int frames);
/* Um recado na tela da escolha. */
void training_ui_notice(const char *text, bool error);

/* Uma ação com uma tela aberta, seja do treino ou do frontend. Devolve a ação
 * do menu que quem chamou precisa fazer: ACTION_RESUME (um estado foi gravado
 * ou carregado: fecha o menu também) ou uma das ACTION_TRAINING_*; 0 se não
 * há nada. */
int training_ui_action(Frontend *fe, InputAction a);
void training_ui_draw(Frontend *fe, int fb_w, int fb_h);

/* No lugar do jogo enquanto ele vai sozinho até a luta. progress: 0 a 1. */
void training_ui_progress(int fb_w, int fb_h, const char *title, const char *text, float progress);
/* O relógio da luta, no alto da imagem. */
void training_ui_clock(const TrainingInfo *t, int frames);

#ifdef __cplusplus
}
#endif

#endif

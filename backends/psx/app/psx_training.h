/*
 * Treino de chefes dos jogos de PlayStation: leva o jogo até um chefe e deixa
 * recomeçar a luta na hora. As telas são as de core/app/training_ui.
 *
 * Preparar é jogar em avanço rápido, sem imagem nem som: o console reinicia, o
 * jogo vai sozinho até a luta (o caminho é dele: PsxTraining.drive) e o
 * momento em que a barra do chefe aparece vira um estado, que as próximas
 * tentativas carregam. Fica só na memória, o da última luta escolhida.
 *
 * Quem chama (psx_app) reinicia o console, roda os quadros, guarda e carrega o
 * estado e mostra as telas. Nada do jogo salvo muda durante o treino.
 */
#ifndef MMX_BACKENDS_PSX_TRAINING_H
#define MMX_BACKENDS_PSX_TRAINING_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "app/training_ui.h"
#include "psx.h"

#ifdef __cplusplus
extern "C" {
#endif

/* A luta, lida da RAM depois de um quadro. */
typedef struct PsxFight {
  bool bar;    /* o chefe está lá, com a barra na tela */
  bool begun;  /* e o jogador já pode agir */
  int boss_hp; /* vale com bar */
  int hp;      /* do jogador */
} PsxFight;

typedef struct PsxTraining {
  TrainingInfo info;
  /* Arma o caminho; quem chama reinicia o console em seguida. */
  void (*arm)(const TrainingChoice *c);
  /* Antes de cada quadro do caminho: os botões que o jogo recebe. */
  uint16_t (*drive)(Psx *p);
  PsxFight (*fight)(const Psx *p);
  /* A luta vai começar: vida cheia e todas as armas. */
  void (*refill)(Psx *p);
  /* Pede a arma; true quando ela já está na mão. */
  bool (*hold_weapon)(const Psx *p, int weapon);
} PsxTraining;

typedef enum PsxTrainingEvent {
  PSX_TRAINING_NONE,
  PSX_TRAINING_MARK,  /* a barra apareceu: guardar o estado (pode vir de novo) */
  PSX_TRAINING_READY, /* preparado: carregar o último guardado */
  PSX_TRAINING_WON,
  PSX_TRAINING_LOST,
  PSX_TRAINING_FAILED, /* não chegou ao chefe */
} PsxTrainingEvent;

/* A luta c é a do estado guardado (não precisa preparar)? */
bool psx_training_ready(const TrainingChoice *c);
/* Começa a preparar (depois de arm e do reinício). */
void psx_training_prepare(const PsxTraining *t, const TrainingChoice *c);
/* A luta desde o começo: chame com o estado guardado já carregado. */
void psx_training_fight(const PsxTraining *t, const TrainingChoice *c);
void psx_training_stop(void);
void psx_training_forget(void); /* o estado guardado não existe mais */

bool psx_training_active(void);
bool psx_training_busy(void); /* preparando: rodar sem mostrar */
float psx_training_progress(void); /* 0 a 1 */
const TrainingChoice *psx_training_choice(void);
int psx_training_frames(void); /* relógio da luta */
int psx_training_attempt(void);

/* Botões do próximo quadro: os do caminho, preparando, ou os do jogador. */
uint16_t psx_training_buttons(Psx *p, uint16_t player);
PsxTrainingEvent psx_training_after_frame(Psx *p);
/* Voltou frames quadros (rebobinar). */
void psx_training_rewound(int frames);

#ifdef __cplusplus
}
#endif

#endif

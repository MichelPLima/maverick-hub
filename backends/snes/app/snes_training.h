/*
 * Treino de chefes: leva o jogo até a porta de um chefe e deixa recomeçar a
 * luta na hora.
 *
 * Preparar é jogar em avanço rápido, sem imagem nem som: o console reinicia
 * com o progresso do treino (o caminho do salvamento automático), a seleção de
 * fases entra na fase pedida com o ponto de retorno que fica antes da porta, e
 * o X anda para a direita até a barra do chefe aparecer. Esse momento vira um
 * estado, um por chefe e equipamento, que as próximas tentativas carregam. Ele
 * também fica na pasta de dados (<id>-treino-<chefe>-<full|none>.sav), para o
 * treino seguinte começar na hora; vale só para a mesma ROM.
 *
 * Quem chama (snes_app) reinicia o console, roda os quadros e mostra as telas.
 * Nada é gravado: o salvamento automático fica desligado durante o treino.
 */
#ifndef MMX_BACKENDS_SNES_TRAINING_H
#define MMX_BACKENDS_SNES_TRAINING_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SNES_TRAINING_MAX_BOSSES 8

/* O que muda de um jogo para o outro. */
typedef struct SnesTraining {
  int boss_count;
  const char *const *bosses;  /* na ordem das fases (1 em diante); termina em NULL */
  const char *const *weapons; /* "Buster" e as armas; termina em NULL */
  const uint8_t *checkpoint;  /* ponto de retorno de cada chefe */
  uint16_t mode, submode;     /* 2 e 0 na seleção de fases, 2 e 4 jogando */
  uint16_t stage, return_point;
  uint16_t boss;              /* objeto com a barra na tela (16 bits; 0 = nenhum), vida em +$27 */
  uint16_t hp;                /* do X, bits 0-6 */
  uint16_t confirm;           /* bit do botão que confirma na seleção de fases */
  /* Arma o caminho do carregamento, com a armadura e os corações (full) ou só
   * o buster; quem chama reinicia o console em seguida. */
  void (*arm)(bool full);
  /* Vida cheia; com weapons, todas as armas também. As armas só vêm quando a
   * luta começa: na entrada, o Magna Centipede (X2) vê a arma dele já ganha e
   * se dá por vencido. */
  void (*refill)(bool weapons);
  /* Pede a arma; true quando ela já está na mão. */
  bool (*hold_weapon)(int weapon);
} SnesTraining;

typedef enum SnesTrainingEvent {
  SNES_TRAINING_NONE,
  SNES_TRAINING_READY,  /* acabou de preparar: a luta vai começar */
  SNES_TRAINING_WON,
  SNES_TRAINING_LOST,
  SNES_TRAINING_FAILED, /* não chegou ao chefe */
} SnesTrainingEvent;

/* Pasta dos estados (termina em barra; vazia: só em memória) e id do jogo. */
void snes_training_set_dir(const char *dir, const char *id);
/* Já tem o estado deste chefe (não precisa reiniciar nem preparar)? */
bool snes_training_cached(const SnesTraining *t, int boss, bool full);
/* Começa a preparar ou, com o estado guardado, carrega (chame
 * snes_training_msu_stale e o after_load depois). false: não deu. */
bool snes_training_start(const SnesTraining *t, int boss, int weapon, bool full);
/* A luta de novo, do começo. */
bool snes_training_restart(void);
/* Sai do treino; os estados guardados ficam para depois. */
void snes_training_stop(void);
/* Esquece os estados em memória (outro jogo). */
void snes_training_clear(void);

bool snes_training_active(void);
bool snes_training_busy(void); /* preparando: rodar sem mostrar */
float snes_training_progress(void); /* 0 a 1 */
int snes_training_boss(void);
int snes_training_frames(void); /* relógio da luta */
int snes_training_attempt(void);
bool snes_training_msu_stale(void); /* do estado carregado */

/* Botões do próximo quadro: os do treino, preparando, ou os do jogador. */
uint16_t snes_training_buttons(uint16_t player);
/* Depois de cada quadro. msu_stale: ver SnesGame.msu_spc_stale. */
SnesTrainingEvent snes_training_after_frame(bool msu_stale);
/* Voltou frames quadros (rebobinar). */
void snes_training_rewound(int frames);

#ifdef __cplusplus
}
#endif

#endif

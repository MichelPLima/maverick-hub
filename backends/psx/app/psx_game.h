/*
 * Um jogo de PlayStation do hub: o que o laço comum (psx_app) precisa saber
 * dele. Todo ponteiro de função pode ser NULL: o jogo não tem aquilo.
 *
 * As opções de um jogo começam pelo id ("mmx4.widescreen"), assim como os
 * arquivos dele na pasta de dados ("mmx4-card.mcr").
 */
#ifndef MMX_BACKENDS_PSX_GAME_H
#define MMX_BACKENDS_PSX_GAME_H

#include <stdbool.h>
#include <stddef.h>

#include "app/app_run.h"
#include "options/options.h"
#include "psx.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PSX_WHEEL_TANK 100

typedef struct PsxGame {
  const char *id;    /* "mmx4" */
  const char *title; /* "Mega Man X4" */
  /* Código gerado (tools/recompiler/psx_recomp.py) e o SHA-256 do executável
   * de que ele veio. NULL: tudo no interpretador. */
  void (*gen_register)(PsxBlockFn *table);
  const char *gen_exe_sha256;
  /* Põe os ganchos das melhorias na tabela de blocos, por cima do código
   * gerado (ou da tabela vazia, no interpretador). */
  void (*install)(PsxBlockFn *table);

  void (*init)(Psx *p, const Options *o); /* começo de cada partida */
  void (*leave)(void);
  void (*apply_option)(const Options *o, const char *key); /* uma "<id>.*" mudou no menu */
  /* Pixels a mais de cada lado (0: tela original) e quadro do meio para os
   * 120 fps. Tem que chamar psx_scene_config. */
  void (*set_view)(Psx *p, int margin, bool mid);
  /* O que o módulo do jogo sabe do quadro em andamento vai junto com o estado,
   * ao lado dele. Ao carregar, side é NULL se o estado não tem essa parte. */
  size_t side_size;
  void (*side_save)(uint8_t *side);
  void (*after_load)(Psx *p, const uint8_t *side);
  void (*after_frame)(Psx *p); /* depois de cada quadro jogado */
  /* Roda de armas (core/ui/wheel.h). update antes de cada quadro, com o
   * analógico direito; select é o atalho das teclas (0 = a arma básica, 1 em
   * diante, PSX_WHEEL_TANK = tanque de vida); draw por cima do jogo. */
  bool (*wheel_enabled)(void);
  void (*wheel_update)(const Psx *p, float x, float y);
  void (*wheel_select)(const Psx *p, int slot);
  void (*wheel_draw)(const Psx *p);
  /* Onde o jogo está ("Sky Lagoon"), para os save states. false: menus. */
  bool (*place)(const Psx *p, char *text, size_t n);
} PsxGame;

/* Roda o jogo até sair ou voltar ao hub. */
AppResult psx_app_run(const PsxGame *game, const AppRun *run);

#ifdef __cplusplus
}
#endif

#endif

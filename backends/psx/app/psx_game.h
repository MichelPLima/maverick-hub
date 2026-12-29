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

typedef struct PsxGame {
  const char *id;    /* "mmx4" */
  const char *title; /* "Mega Man X4" */
  /* Código gerado (tools/recompiler/psx_recomp.py) e o SHA-256 do executável
   * de que ele veio. NULL: tudo no interpretador. */
  void (*gen_register)(PsxBlockFn *table);
  const char *gen_exe_sha256;

  void (*init)(Psx *p, const Options *o); /* começo de cada partida */
  void (*leave)(void);
  void (*apply_option)(const Options *o, const char *key); /* uma "<id>.*" mudou no menu */
  void (*after_load)(Psx *p);  /* um estado foi carregado */
  void (*after_frame)(Psx *p); /* depois de cada quadro jogado */
  /* Onde o jogo está ("Sky Lagoon"), para os save states. false: menus. */
  bool (*place)(const Psx *p, char *text, size_t n);
} PsxGame;

/* Roda o jogo até sair ou voltar ao hub. */
AppResult psx_app_run(const PsxGame *game, const AppRun *run);

#ifdef __cplusplus
}
#endif

#endif

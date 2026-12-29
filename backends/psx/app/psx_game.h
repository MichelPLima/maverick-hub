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
#include "app/saved_game.h"
#include "options/options.h"
#include "mods/patch.h"
#include "psx.h"
#include "psx_gen.h"
#include "psx_glow.h"
#include "psx_training.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PSX_WHEEL_TANK 100

typedef struct PsxGame {
  const char *id;    /* "mmx4" */
  const char *title; /* "Mega Man X4" */
  /* Código gerado (tools/recompiler/psx_recomp.py) e de que trechos do
   * executável ele veio. NULL: tudo no interpretador. */
  void (*gen_register)(PsxBlockFn *table);
  const PsxGenCode *gen_code;
  /* Põe os ganchos das melhorias na tabela de blocos, por cima do código
   * gerado (ou da tabela vazia, no interpretador). */
  void (*install)(PsxBlockFn *table);

  void (*init)(Psx *p, const Options *o); /* começo de cada partida */
  void (*leave)(void);
  void (*apply_option)(const Options *o, const char *key); /* uma "<id>.*" mudou no menu */
  /* Pixels a mais de cada lado (0: tela original), quadro do meio para os
   * 120 fps e mapa de códigos para o brilho. Tem que chamar psx_scene_config. */
  void (*set_view)(Psx *p, int margin, bool mid, bool marks);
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
  void (*rumble_set_enabled)(bool on); /* input.rumble */

  /* Salvamento automático. Carregar arma o caminho e o laço reinicia o
   * console; enquanto busy, os quadros rodam sem imagem com os botões de
   * drive. */
  void (*save_init)(const char *path);
  void (*save_set_auto)(bool on);
  bool (*save_after_frame)(const Psx *p); /* true: gravou agora */
  int (*save_list)(SavedGame *out, int max);
  bool (*save_load)(int id);
  bool (*busy)(void);
  uint16_t (*drive)(Psx *p);
  void (*cancel)(void); /* desiste do caminho */

  const PsxTraining *training; /* treino de chefes; NULL: não tem */
  const PsxGlowGame *glow;     /* aprimoramentos visuais; NULL: não tem */
} PsxGame;

/* Roda o jogo até sair ou voltar ao hub. */
AppResult psx_app_run(const PsxGame *game, const AppRun *run);

/* A tradução serve para este disco? (SnesGame.check_patch) */
PatchStatus psx_app_check_patch(const char *rom_path, const char *patch_path);

#ifdef __cplusplus
}
#endif

#endif

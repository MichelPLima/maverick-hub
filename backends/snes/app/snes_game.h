/*
 * Um jogo do hub: o que o laço comum (snes_app) precisa saber dele.
 *
 * O laço comum cuida da linha de comando, das opções, do hub, dos menus, da
 * ROM, da recompilação, do quadro, da apresentação e das ferramentas de
 * teste. O jogo entra com os endereços e com os ganchos das melhorias. Todo
 * ponteiro de função pode ser NULL: o jogo não tem aquilo.
 *
 * As chaves de opção de um jogo começam pelo id ("mmx1.widescreen"), assim
 * como os arquivos dele na pasta de dados ("mmx1-estado.sav").
 */
#ifndef MMX_BACKENDS_SNES_GAME_H
#define MMX_BACKENDS_SNES_GAME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "app/app_run.h"
#include "app/training_ui.h"
#include "mods/patch.h"
#include "options/options.h"
#include "snes_training.h"
#include "ui/menu.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Código gerado por tools/recompiler/build_gen.py (<id>_gen.c). */
#define SNES_GEN_TABLE_VERSION 5
typedef struct SnesGenRoutine {
  unsigned addr;
  int is_long;
  int needs_fiber;
  int entry_p; /* bits M/X do P com que o código foi gerado */
} SnesGenRoutine;
typedef struct SnesGenTasks {
  unsigned task_id, task_start;
  const unsigned *yield;
  int yield_count;
  const unsigned *exit;
  int exit_count;
} SnesGenTasks;
typedef struct SnesGen {
  const int *version;
  const SnesGenRoutine *routines;
  const int *routine_count;
  const SnesGenTasks *tasks;
  void (*register_all)(void);
} SnesGen;
/* Declara as tabelas de <id>_gen.c e define um SnesGen com o nome dado. */
#define SNES_GEN_DECLARE(id, name)               \
  extern const int id##_gen_table_version;       \
  extern const SnesGenRoutine id##_gen_routines[]; \
  extern const int id##_gen_routine_count;       \
  extern const SnesGenTasks id##_gen_tasks;      \
  void id##_gen_register_all(void);              \
  static const SnesGen name = {&id##_gen_table_version, id##_gen_routines, &id##_gen_routine_count, \
                               &id##_gen_tasks, id##_gen_register_all}

/* Qual imagem vai para o vídeo (com 120 fps a tela mostra o quadro anterior,
 * depois o do meio). */
typedef enum SnesPresent {
  SNES_PRESENT_CURRENT,  /* a do último quadro (snes_frame_image) */
  SNES_PRESENT_PREVIOUS, /* a do quadro anterior (guardada pelo 120 fps) */
  SNES_PRESENT_MIDDLE,   /* a do meio (snes_frame_interp_pass) */
} SnesPresent;

#define SNES_WHEEL_TANK 100

typedef struct SnesGame {
  /* Jogo de outro console (backends/psx/app): o hub, as opções e a linha de
   * comando são os daqui, e a partida roda no laço dele. Só valem id, title,
   * rom_toml, menu, run, check_patch e, para o menu, training_info e has_save. */
  AppResult (*run)(const AppRun *run);
  /* Jogo em disco: confere o patch (PPF ou xdelta) antes de abrir o jogo. O
   * disco feito de um xdelta fica no arquivo cache; só demora na primeira vez,
   * e progress acompanha. */
  PatchStatus (*check_patch)(const char *rom_path, const char *patch_path, const char *cache,
                             PatchProgress progress, void *user);

  const char *id;       /* "mmx1" */
  const char *title;    /* "Mega Man X" */
  const char *rom_toml; /* texto do config/rom.toml */
  const SnesGen *gen;   /* NULL sem código gerado */

  /* Seções do menu próprias do jogo (Jogo, Melhorias, Aprimoramentos
   * visuais), entre Vídeo e Mods. As melhorias do laço comum (120 fps, sem
   * lentidão, sprites sem limite) entram aqui quando valem para o jogo. */
  const MenuItem *menu;
  int menu_count;

  /* Começo de cada partida, depois da recompilação e das fibers: registra os
   * ganchos (snes_hooks_add) e aplica as opções. */
  void (*init)(const Options *o);
  /* Volta ao hub: desliga o que mexe na imagem. Os ganchos de PC são tirados
   * pelo laço comum. */
  void (*leave)(void);
  /* Uma opção "<id>.*" mudou no menu (as do laço comum não passam aqui). */
  void (*apply_option)(const Options *o, const char *key);
  /* 120 fps ligado ou desligado. */
  void (*set_interp)(bool on);
  /* Depois de carregar um save state ou reiniciar o console. */
  void (*after_load)(void);

  /* Quadro. */
  void (*set_wide_extra)(int extra); /* antes do quadro; NULL: sem widescreen */
  void (*wide_bars)(int *left, int *right); /* tarja das margens deste quadro */
  void (*after_image)(void); /* depois do quadro e da tarja, antes do comparador */
  /* Desenha por cima da imagem, antes de video_upload_game; na do meio, uma vez
   * por passada (snes_frame_interp_pass). */
  const uint32_t *(*present_image)(SnesPresent which, const uint32_t *img, int w, int h);
  void (*present)(SnesPresent which, int w, int h); /* depois de video_upload_game */

  /* Roda de armas. update antes de cada quadro, com o analógico direito;
   * select é o atalho das teclas (0 = buster, 1 em diante a arma,
   * SNES_WHEEL_TANK = usar um sub-tanque); draw nas camadas do vídeo. */
  bool (*wheel_enabled)(void);
  void (*wheel_update)(float x, float y);
  void (*wheel_select)(int slot);
  void (*wheel_draw)(int fb_w, int fb_h);

  /* MSU-1. init recebe a pasta padrão; spc_stale e after_load guardam o
   * estado do SPC junto do save state. */
  void (*msu_init)(const Options *o, const char *default_dir);
  void (*msu_set_enabled)(bool on);
  void (*msu_after_frame)(void);
  bool (*msu_spc_stale)(void);
  void (*msu_after_load)(bool spc_stale);
  /* Rebobinando: a cada estado que volta, e quando o jogo segue. */
  void (*msu_rewind)(bool spc_stale);
  void (*msu_rewind_end)(void);

  /* Vibração do controle. */
  void (*rumble_set_enabled)(bool on);
  void (*rumble_after_frame)(void);

  /* Treino de chefes; NULL: o jogo não tem. */
  const SnesTraining *training;
  /* Jogo de outro console: o que o treino dele oferece e se tem o "Carregar
   * jogo salvo". */
  const TrainingInfo *training_info;
  bool has_save;

  /* Onde o jogo está ("Spark Mandrill"), para os save states. false: menus. */
  bool (*place)(char *text, size_t n);

  /* Salvamento automático do progresso. */
  void (*save_init)(const char *path);
  void (*save_set_auto)(bool on);
  bool (*save_exists)(void);
  bool (*save_after_frame)(void); /* true: gravou agora */
  bool (*save_load)(void);        /* arma o carregamento; o laço reinicia o console */
  bool (*save_summary)(char *text, size_t n); /* o que o arquivo guarda, no idioma atual */

  /* Sem lentidão: fator do overclock (0: o jogo não tem a opção) e o laço de
   * espera do NMI, que anda em tempo normal. */
  int overclock_factor;
  uint32_t mode_addr; /* WRAM: modo principal, 0 ou $80 no título e nas demonstrações (sem overclock) */
  uint32_t idle_first, idle_last;

  /* Comparador por quadro (ver frame_compare.h). */
  uint32_t logical_frame_addr;
  void (*compare_mask)(const uint8_t *rom, const uint8_t *rec, const uint8_t *before, uint8_t *ignore);
  bool (*frame_done)(const uint8_t *wram);
  void (*compare_report)(void);

  /* Depuração: MMX_SOUND_TRACE, MMX_SOUND_INJECT (o texto) e MMX_OBJ_TRACE
   * (o arquivo). */
  void (*trace_sound)(long frame);
  void (*inject_sound)(long frame, const char *spec);
  void (*trace_objects)(long frame, const char *path);
} SnesGame;

/* O programa: games é a lista dos jogos com módulo, na ordem do hub. */
int snes_app_main(int argc, char **argv, const SnesGame *const *games, int game_count);

#ifdef __cplusplus
}
#endif

#endif

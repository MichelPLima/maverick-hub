/*
 * Uma partida, do ponto de vista do programa: quem lê a linha de comando e
 * mostra o hub (backends/snes/app) passa isto ao laço do console do jogo.
 */
#ifndef MMX_CORE_APP_APP_RUN_H
#define MMX_CORE_APP_APP_RUN_H

#include <stdbool.h>

#include "app/frontend.h"

#ifdef __cplusplus
extern "C" {
#endif

/* "N:arquivo" da linha de comando: algo a gravar no quadro N. */
typedef struct AppAt {
  long frame;
  const char *path;
} AppAt;

typedef struct AppRun {
  Frontend *fe; /* opções e menu do jogo, já montados */
  const char *rom_path;
  const char *patch_path; /* tradução ou mod do disco, já conferido, ou NULL */
  const char *patch_cache; /* onde fica o disco feito de um xdelta */
  bool headless;
  /* Ferramentas de teste (ver docs/build.md); o padrão de tudo é desligado. */
  const char *pad_path;   /* --pad */
  const char *option_at;  /* --option-at */
  const char *load_state; /* --load-state */
  long start_frame, exit_frame; /* exit_frame -1: sem fim */
  const AppAt *shots, *window_shots, *interp_shots, *save_states;
  int shot_n, window_shot_n, interp_shot_n, save_state_n;
  bool perf;
  bool interpreted; /* --recomp off */
  bool from_hub;
  bool training; /* pedido no hub: começa no treino de chefes */
  /* O menu do jogo muda durante o treino: refaz a lista de itens. */
  void (*refresh_menu)(Frontend *fe, bool training);
  /* O hub atrás da pergunta do jogo salvo. */
  void (*draw_hub)(Frontend *fe, int fb_w, int fb_h);
} AppRun;

typedef enum AppResult { APP_QUIT, APP_TO_HUB, APP_ERROR } AppResult;

#ifdef __cplusplus
}
#endif

#endif

/*
 * O que os laços dos consoles (backends/snes/app, backends/psx/app) têm em
 * comum na apresentação: opções e o arquivo delas, modo Original / Remaster,
 * menu, telas abertas por ele (botões e lugares de save state) e capturas.
 */
#ifndef MMX_CORE_APP_FRONTEND_H
#define MMX_CORE_APP_FRONTEND_H

#include <stdbool.h>

#include "input/input.h"
#include "options/options.h"
#include "options/profile.h"
#include "ui/menu.h"
#include "ui/slots.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Ações dos itens do menu. */
enum {
  ACTION_RESUME = 1,
  ACTION_QUIT,
  ACTION_INSTALL_MOD,
  ACTION_INSTALL_MOD_FOLDER,
  ACTION_OPEN_MODS,
  ACTION_HUB,
  ACTION_SAVE_STATE,
  ACTION_LOAD_STATE,
  ACTION_LOAD_SAVE,
  ACTION_REMAP,
  ACTION_TRAINING, /* abre a escolha do chefe */
  ACTION_TRAINING_START,
  ACTION_TRAINING_RESTART,
  ACTION_TRAINING_EXIT,
};

#define FE_MAX_GAMES 8

/* Os lugares de save state do jogo atual. */
typedef struct FrontendSlots {
  void (*view)(Slots *s);
  bool (*save)(int slot);
  bool (*load)(int slot);
} FrontendSlots;

typedef enum FrontendScreen { FE_SCREEN_NONE, FE_SCREEN_REMAP, FE_SCREEN_SLOTS, FE_SCREEN_APP } FrontendScreen;

typedef struct Frontend {
  Options *file;    /* o que vai para o arquivo */
  Options *eff;     /* arquivo + --set: o que vale nesta execução */
  const char *path; /* arquivo de opções */
  bool dirty;
  bool batch; /* várias opções de uma vez: grava só no fim */
  int shot_counter;
  bool menu_open;
  Menu menu;
  const char *game_ids[FE_MAX_GAMES]; /* jogos com módulo, para o modo */
  int game_count;
  int screen; /* FrontendScreen; de FE_SCREEN_APP em diante, telas do laço */
  FrontendSlots slots;
  char slot_key[96]; /* "<id>.state_slot": o último lugar usado, de 1 a 6 */
} Frontend;

typedef void (*FrontendApply)(Frontend *fe, const char *key);

/* Opções. fe_set_option grava na hora: no Android o app costuma ser encerrado
 * pelo sistema, sem passar pelo fim do main. */
void fe_set_option(Frontend *fe, const char *key, const char *value);
/* Uma escolha do menu mudou (o item "Modo" troca várias). apply põe cada
 * opção em vigor; pode ser NULL. */
void fe_change_option(Frontend *fe, const char *key, const char *value, FrontendApply apply);
void fe_set_profile(Frontend *fe, Profile p, FrontendApply apply);
/* Depois de ler o arquivo: um jogo novo no hub acompanha o modo Remaster. */
void fe_join_profile(Frontend *fe);
/* O item "Modo" do menu acompanha as opções. */
void fe_sync_profile(Frontend *fe);
/* A escolha seguinte de uma opção de vídeo (F2 e F3). */
void fe_cycle_choice(Frontend *fe, const char *key, const char *const *names, int count, int def);

/* Opções de vídeo no core/video. */
void fe_apply_video(const Options *o);
/* Põe em vigor uma opção que não depende do jogo nem do console (vídeo, tela
 * cheia, volume, toque, painel de desempenho, idioma). */
void fe_apply_common(Frontend *fe, const char *key);
void fe_toggle_fullscreen(Frontend *fe);

/* O último lugar de save state usado (0 a SLOTS_COUNT - 1). */
int fe_state_slot(const Frontend *fe);

/* Telas por cima do menu. */
void fe_open_remap(Frontend *fe);
void fe_open_slots(Frontend *fe, bool saving);
void fe_close_screen(Frontend *fe);
/* Uma ação com a tela de botões ou de lugares aberta. true: um estado foi
 * gravado ou carregado (fecha o menu também). */
bool fe_screen_action(Frontend *fe, InputAction a);
void fe_screen_draw(Frontend *fe, int fb_w, int fb_h);

/* Captura da janela inteira, com filtro e camadas (testes sem olhar a tela). */
void fe_window_shot(const char *path, int fb_w, int fb_h);

/* Testes: MMX_MENU_SHOT="voltas:arquivo.png" captura a janela na volta N com o
 * menu aberto. true: capturou (é para sair). */
bool fe_test_menu_shot(int fb_w, int fb_h);
/* Testes: spec ("quadro:chave=valor[,...]", ou MMX_OPTION_AT se NULL) muda uma
 * opção no quadro dado, como o menu, sem gravar no arquivo. */
void fe_test_option_at(Frontend *fe, const char *spec, long frame, FrontendApply apply);

/* Solta as opções, grava o que faltou e fecha som, vídeo e janela. */
void fe_shutdown(Frontend *fe, bool headless);

#ifdef __cplusplus
}
#endif

#endif

/*
 * Tela dos lugares de save state: seis quadros com a miniatura, onde o jogo
 * estava e a data. Desenhada por cima do jogo parado, como o menu. Quem chama
 * preenche os lugares e grava ou carrega o escolhido.
 */
#ifndef MMX_CORE_SLOTS_H
#define MMX_CORE_SLOTS_H

#include <stdbool.h>

#include "input/input.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SLOTS_COUNT 6

typedef struct SlotView {
  bool used;
  int image; /* video_image_create, ou -1 sem miniatura */
  char place[48]; /* onde estava ("Spark Mandrill"); pode ser vazio */
  char when[32];  /* "24/12/2026 21:30"; pode ser vazio */
} SlotView;

typedef struct Slots {
  bool saving; /* gravar (qualquer lugar) ou carregar (só os usados) */
  int cursor;
  int current; /* o lugar do F5 e do F8, marcado na tela */
  SlotView slot[SLOTS_COUNT];
  const char *notice; /* recado; some ao mudar de lugar */
  bool confirm;       /* já avisou que o lugar está ocupado */
} Slots;

typedef enum SlotsEvent { SLOTS_EVENT_NONE, SLOTS_EVENT_PICK, SLOTS_EVENT_BACK } SlotsEvent;

/* PICK: o lugar é s->cursor. */
SlotsEvent slots_handle(Slots *s, InputAction a);
/* Toque em (px, py): o primeiro escolhe o lugar, o segundo confirma. */
SlotsEvent slots_pointer(Slots *s, float px, float py, int fb_w, int fb_h);
void slots_draw(const Slots *s, int fb_w, int fb_h);

#ifdef __cplusplus
}
#endif

#endif

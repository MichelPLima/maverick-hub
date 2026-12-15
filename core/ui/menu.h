/*
 * Menu do hub: uma lista de itens desenhada por cima do jogo pelo core/video.
 *
 * Um item de escolha está ligado a uma chave das opções. O menu só lê as
 * opções; quando o usuário muda um valor, menu_handle devolve
 * MENU_EVENT_CHANGED com a chave e o valor novos, e quem chamou grava.
 */
#ifndef MMX_CORE_MENU_H
#define MMX_CORE_MENU_H

#include <stdbool.h>

#include "input/input.h"
#include "options/options.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum MenuItemKind {
  MENU_ITEM_CHOICE, /* valor de uma opção, mudado com esquerda e direita */
  MENU_ITEM_ACTION, /* devolve o id ao confirmar */
  MENU_ITEM_HEADER, /* título de seção, não selecionável */
} MenuItemKind;

typedef struct MenuItem {
  MenuItemKind kind;
  const char *label;
  /* Escolha: chave, valores gravados e rótulos (mesmo tamanho, terminados
   * em NULL) e índice do padrão. */
  const char *key;
  const char *const *values;
  const char *const *labels;
  int def;
  /* Ação. */
  int action;
  /* Item visível, mas que ainda não funciona (mostra o aviso). */
  const char *unavailable;
  /* Explicação mostrada no rodapé quando o item está escolhido. */
  const char *help;
} MenuItem;

typedef struct Menu {
  const char *title;
  const MenuItem *items;
  int count;
  int cursor;
  /* Recado no rodapé (resultado de uma ação); quem chamou limpa. */
  const char *notice;
  bool notice_error;
  /* Rolagem: primeiro item à vista. Só muda quando o cursor sai da vista
   * (pelas setas, com uma linha de folga); o toque não rola, para o segundo
   * toque cair no mesmo item. Mantido pelo menu. */
  int first;
  bool touched;
} Menu;

typedef enum MenuEvent {
  MENU_EVENT_NONE,
  MENU_EVENT_CHANGED, /* changed_key = changed_value */
  MENU_EVENT_ACTION,  /* action */
  MENU_EVENT_BACK,
} MenuEvent;

typedef struct MenuResult {
  MenuEvent event;
  const char *changed_key;
  const char *changed_value;
  int action;
} MenuResult;

/* Põe o cursor no primeiro item selecionável. */
void menu_reset(Menu *m);
MenuResult menu_handle(Menu *m, InputAction a, const Options *o);
/* Desenha o menu centralizado num framebuffer de fb_w x fb_h. */
void menu_draw(Menu *m, const Options *o, int fb_w, int fb_h);
/* Toque em (px, py), em pixels do framebuffer: o primeiro escolhe o item, o
 * segundo no mesmo item confirma ou muda o valor. */
MenuResult menu_pointer(Menu *m, float px, float py, const Options *o, int fb_w, int fb_h);

/* Escala de texto do hub para a altura do framebuffer. */
float ui_scale(int fb_h);

#ifdef __cplusplus
}
#endif

#endif

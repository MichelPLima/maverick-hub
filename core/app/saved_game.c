/* Pergunta do jogo salvo: ver saved_game.h. */
#include "app/saved_game.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host/host.h"
#include "input/touch.h"
#include "ui/menu.h"
#include "video/video.h"

int saved_game_ask(Frontend *fe, const SavedGame *saves, int count, bool starting,
                   void (*behind)(Frontend *fe, int fb_w, int fb_h)) {
  MenuItem items[SAVED_GAME_MAX + 1];
  int n_items = 0;
  for (int i = 0; i < count && i < SAVED_GAME_MAX; i++)
    items[n_items++] = (MenuItem){MENU_ITEM_ACTION, saves[i].label, NULL, NULL, NULL, 0, i + 1, NULL, saves[i].summary};
  if (starting)
    items[n_items++] = (MenuItem){MENU_ITEM_ACTION, "Começar do início", NULL, NULL, NULL, 0, 0, NULL,
                                  "Vai para o título. O salvamento só é trocado quando o jogo novo salvar."};
  else
    items[n_items++] = (MenuItem){MENU_ITEM_ACTION, "Voltar", NULL, NULL, NULL, 0, 0, NULL, NULL};
  Menu m;
  memset(&m, 0, sizeof(m));
  m.title = starting ? "Jogo salvo encontrado" : "Carregar jogo salvo";
  m.items = items;
  m.count = n_items;
  menu_reset(&m);
  for (;;) {
    touch_set_context(TOUCH_CONTEXT_MENU);
    InputAction actions[32];
    int n = host_poll(actions, 32);
    for (int i = 0; i < n; i++) {
      if (actions[i] == INPUT_ACTION_QUIT) return SAVED_QUIT;
      if (actions[i] == INPUT_ACTION_FULLSCREEN) {
        fe_toggle_fullscreen(fe);
        continue;
      }
      MenuResult r;
      if (actions[i] == INPUT_ACTION_POINTER) {
        float px, py;
        int pw, ph;
        touch_pointer(&px, &py);
        host_drawable_size(&pw, &ph);
        r = menu_pointer(&m, px, py, fe->eff, pw, ph);
      } else {
        r = menu_handle(&m, actions[i], fe->eff);
      }
      if (r.event == MENU_EVENT_ACTION) return r.action ? saves[r.action - 1].id : SAVED_NONE;
      if (r.event == MENU_EVENT_BACK) return SAVED_NONE;
    }
    int fw, fh;
    host_drawable_size(&fw, &fh);
    video_begin(fw, fh);
    if (behind) behind(fe, fw, fh);
    menu_draw(&m, fe->eff, fw, fh);
    touch_draw(fw, fh);
    video_end();
    if (getenv("MMX_SAVE_ASK_TEST")) { /* testes: captura e escolhe (valor "arquivo.png:load" carrega; ":load1", o segundo) */
      char path[1100];
      snprintf(path, sizeof(path), "%s", getenv("MMX_SAVE_ASK_TEST"));
      char *load = strstr(path, ":load");
      if (load) *load = 0;
      fe_window_shot(path, fw, fh);
      return load ? saves[load[5] ? atoi(load + 5) : 0].id : SAVED_NONE;
    }
    host_present();
    host_wait_frame(60.0);
  }
}

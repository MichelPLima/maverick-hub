/* Telas do treino de chefes: ver training_ui.h. */
#include "app/training_ui.h"

#include <stdio.h>
#include <string.h>

#include "host/host.h"
#include "input/touch.h"
#include "ui/i18n.h"
#include "ui/menu.h"
#include "ui/theme.h"
#include "video/video.h"

static const char *const k_gear_values[] = {"full", "none", NULL};
static const char *const k_gear_labels[] = {"Armadura e corações", "Só o X", NULL};

static const TrainingInfo *s_info;
static MenuItem s_items[9];
static Menu s_menu; /* a escolha do chefe, ou o resultado da luta */
static char s_text[160], s_note[160];
static char s_keys[4][64]; /* as chaves dos itens */

const char *training_gear_name(bool full) { return k_gear_values[full ? 0 : 1]; }

static const char *key(int i, const char *id, const char *name) {
  snprintf(s_keys[i], sizeof(s_keys[i]), "%s.training.%s", id, name);
  return s_keys[i];
}

static int choice(const Options *o, const char *id, const char *name, const char *const *values) {
  char k[64];
  snprintf(k, sizeof(k), "%s.training.%s", id, name);
  return values ? options_get_choice(o, k, values, 0) : 0;
}

TrainingChoice training_ui_choice(const Options *o, const TrainingInfo *t) {
  TrainingChoice c;
  c.boss = choice(o, t->id, "boss", t->bosses);
  c.character = choice(o, t->id, "character", t->characters);
  c.weapon = choice(o, t->id, "weapon", t->weapons[c.character]);
  c.full = choice(o, t->id, "gear", k_gear_values) == 0;
  return c;
}

/* Os itens dependem do personagem: refeitos quando ele muda. */
static void choice_items(const Options *o) {
  const TrainingInfo *t = s_info;
  int who = choice(o, t->id, "character", t->characters), n = 0;
  const char *const *gear = t->gear_labels[who] ? t->gear_labels[who] : k_gear_labels;
  s_items[n++] = (MenuItem){MENU_ITEM_HEADER, "Luta", NULL, NULL, NULL, 0, 0, NULL, NULL};
  if (t->characters)
    s_items[n++] = (MenuItem){MENU_ITEM_CHOICE, "Personagem", key(3, t->id, "character"), t->characters,
                              t->characters, 0, 0, NULL, NULL};
  s_items[n++] =
      (MenuItem){MENU_ITEM_CHOICE, "Chefe", key(0, t->id, "boss"), t->bosses, t->bosses, 0, 0, NULL, NULL};
  if (t->weapons[who])
    s_items[n++] = (MenuItem){MENU_ITEM_CHOICE, "Arma", key(1, t->id, "weapon"), t->weapons[who], t->weapons[who], 0,
                              0, NULL, "A primeira arma. As outras também ficam disponíveis."};
  s_items[n++] = (MenuItem){MENU_ITEM_CHOICE, "Equipamento", key(2, t->id, "gear"), k_gear_values, gear, 0, 0, NULL,
                            NULL};
  s_items[n++] = (MenuItem){MENU_ITEM_HEADER, "", NULL, NULL, NULL, 0, 0, NULL, NULL};
  s_items[n++] = (MenuItem){MENU_ITEM_ACTION, "Começar a luta", NULL, NULL, NULL, 0, ACTION_TRAINING_START, NULL,
                            "O treino não mexe no jogo salvo."};
  s_items[n++] = (MenuItem){MENU_ITEM_ACTION, "Voltar", NULL, NULL, NULL, 0, ACTION_RESUME, NULL, NULL};
  s_menu.count = n;
}

void training_ui_open(Frontend *fe, const TrainingInfo *t) {
  s_info = t;
  memset(&s_menu, 0, sizeof(s_menu));
  s_menu.title = "Treino de chefes";
  s_menu.items = s_items;
  choice_items(fe->eff);
  menu_reset(&s_menu);
  fe->screen = TRAINING_SCREEN_CHOICE;
}

/* O tempo de uma luta: "0:42,3". */
static void fight_time(char *text, size_t n, const TrainingInfo *t, int frames) {
  int tenths = (int)((double)frames * 10.0 / t->frame_rate);
  snprintf(text, n, "%d:%02d%c%d", tenths / 600, tenths / 10 % 60, i18n_lang() == LANG_EN ? '.' : ',', tenths % 10);
}

void training_ui_open_result(Frontend *fe, const TrainingInfo *t, const TrainingChoice *c, int frames) {
  char k[64], now[24], best_text[24], value[16];
  /* O recorde é do chefe e do personagem (o primeiro não aparece na chave). */
  if (c->character) snprintf(k, sizeof(k), "%s.training.best.%s.%d", t->id, t->characters[c->character], c->boss + 1);
  else snprintf(k, sizeof(k), "%s.training.best.%d", t->id, c->boss + 1);
  int best = options_get_int(fe->eff, k, 0);
  bool record = best <= 0 || frames < best;
  if (record) {
    snprintf(value, sizeof(value), "%d", frames);
    fe_set_option(fe, k, value);
  }
  fight_time(now, sizeof(now), t, frames);
  snprintf(s_text, sizeof(s_text), tr("%s vencido em %s"), t->bosses[c->boss], now);
  if (record && best > 0) {
    fight_time(best_text, sizeof(best_text), t, best);
    snprintf(s_note, sizeof(s_note), tr("Novo recorde! O anterior era %s."), best_text);
  } else if (record) {
    snprintf(s_note, sizeof(s_note), "%s", tr("Primeiro recorde deste chefe."));
  } else {
    fight_time(best_text, sizeof(best_text), t, best);
    snprintf(s_note, sizeof(s_note), tr("Recorde deste chefe: %s."), best_text);
  }
  s_info = t;
  s_items[0] = (MenuItem){MENU_ITEM_ACTION, "Lutar de novo", NULL, NULL, NULL, 0, ACTION_TRAINING_RESTART, NULL, NULL};
  s_items[1] = (MenuItem){MENU_ITEM_ACTION, "Outro chefe ou arma", NULL, NULL, NULL, 0, ACTION_TRAINING, NULL, NULL};
  s_items[2] = (MenuItem){MENU_ITEM_ACTION, "Sair do treino", NULL, NULL, NULL, 0, ACTION_TRAINING_EXIT, NULL, NULL};
  memset(&s_menu, 0, sizeof(s_menu));
  s_menu.title = s_text;
  s_menu.items = s_items;
  s_menu.count = 3;
  s_menu.notice = s_note;
  menu_reset(&s_menu);
  fe->screen = TRAINING_SCREEN_RESULT;
}

void training_ui_notice(const char *text, bool error) {
  snprintf(s_note, sizeof(s_note), "%s", text);
  s_menu.notice = s_note;
  s_menu.notice_error = error;
}

int training_ui_action(Frontend *fe, InputAction a) {
  if (fe->screen < FE_SCREEN_APP) return fe_screen_action(fe, a) ? ACTION_RESUME : 0;
  float px = 0, py = 0;
  int pw = 0, ph = 0;
  if (a == INPUT_ACTION_POINTER) {
    touch_pointer(&px, &py);
    host_drawable_size(&pw, &ph);
  }
  MenuResult r = a == INPUT_ACTION_POINTER ? menu_pointer(&s_menu, px, py, fe->eff, pw, ph)
                                           : menu_handle(&s_menu, a, fe->eff);
  if (r.event == MENU_EVENT_CHANGED) {
    fe_set_option(fe, r.changed_key, r.changed_value);
    choice_items(fe->eff);
  }
  if (r.event == MENU_EVENT_ACTION && r.action == ACTION_TRAINING) training_ui_open(fe, s_info);
  else if (r.event == MENU_EVENT_ACTION && r.action != ACTION_RESUME) return r.action;
  /* Voltar: da escolha, para o menu; do resultado, sai do treino. */
  else if (r.event == MENU_EVENT_BACK && fe->screen == TRAINING_SCREEN_RESULT) return ACTION_TRAINING_EXIT;
  else if (r.event == MENU_EVENT_BACK || r.event == MENU_EVENT_ACTION) fe_close_screen(fe);
  return 0;
}

void training_ui_draw(Frontend *fe, int fw, int fh) {
  if (fe->screen < FE_SCREEN_APP) fe_screen_draw(fe, fw, fh);
  else menu_draw(&s_menu, fe->eff, fw, fh);
}

void training_ui_progress(int fw, int fh, const char *title, const char *text, float progress) {
  float ox, oy, u = theme_unit(fw, fh, &ox, &oy), s = theme_text_scale(u, 1.0f);
  theme_background((float)fw, (float)fh, u);
  float w = 260 * u, need = video_text_width_styled(s, &theme_white, text) + 24 * u;
  if (need > w) w = need;
  float h = 62 * u, x = ((float)fw - w) * 0.5f, y = ((float)fh - h) * 0.5f;
  theme_panel(x, y, w, h, u, true, false);
  video_draw_text_styled(x + 12 * u, y + 12 * u, s, &theme_chrome, title);
  video_draw_text_styled(x + 12 * u, y + 26 * u, s, &theme_white, text);
  float bw = w - 24 * u;
  video_fill_rect(x + 12 * u, y + 42 * u, bw, 7 * u, 0x040A1CFFu);
  video_fill_rect_v(x + 13 * u, y + 43 * u, (bw - 2 * u) * progress, 5 * u, 0xFFF0A0FFu, 0xF08818FFu);
}

void training_ui_clock(const TrainingInfo *t, int frames) {
  float gx, gy, gw, gh, sx, sy;
  video_game_rect(&gx, &gy, &gw, &gh, &sx, &sy);
  char text[24];
  fight_time(text, sizeof(text), t, frames);
  float s = sy < 1 ? 1 : (float)(int)sy, w = video_text_width_styled(s, &theme_white, text);
  float x = (float)(int)(gx + (gw - w) * 0.5f), y = (float)(int)(gy + 5 * sy);
  if (y < touch_menu_bottom() + 5 * s) y = (float)(int)(touch_menu_bottom() + 5 * s);
  video_fill_rect(x - 4 * s, y - 3 * s, w + 7 * s, 13 * s, 0x04081CB0u);
  video_draw_text_styled(x, y, s, &theme_white, text);
}

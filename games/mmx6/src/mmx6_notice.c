/* Ver mmx6_notice.h. */
#include "mmx6_notice.h"

#include <math.h>
#include <stdio.h>

#include "mmx6_nightmare.h"
#include "ui/i18n.h"
#include "ui/theme.h"
#include "video/video.h"

/* Na ordem das fases: o efeito que cada uma causa e as armas que ela dá. */
static const struct {
  const char *effect, *from, *weapon, *technique;
} k_effects[] = {
    {"BUG", "Amazon Area", "Yammar Option", NULL},
    {"ICE", "North Pole Area", "Ice Burst", "Hyoroga"},
    {"FIRE", "Magma Area", "Magma Blade", "Shoenzan"},
    {"IRON", "Recycle Lab", "Metal Anchor", "Rakukojin"},
    {"CUBE", "Central Museum", "Ground Dash", "Sentsuizan"},
    {"RAIN", "Inami Temple", "Meteor Rain", "Ensuizan"},
    {"MIRROR", "Laser Institute", "Guard Shell", NULL},
    {"DARK", "Weapon Center", "Ray Arrow", "Rekkoha"},
};

#define LINES 4

void mmx6_notice_draw(const Psx *p) {
  Mmx6NightmareState state;
  if (!mmx6_nightmare_state(p, &state)) return;
  const int i = state.effect - 1;
  char text[LINES][96];
  snprintf(text[0], sizeof(text[0]), "NIGHTMARE %s", k_effects[i].effect);
  snprintf(text[1], sizeof(text[1]), "%s: %s", tr("Vem de"), k_effects[i].from);
  if (k_effects[i].technique) snprintf(text[2], sizeof(text[2]), "%s: %s (Zero: %s)", tr("Arma"), k_effects[i].weapon, k_effects[i].technique);
  else snprintf(text[2], sizeof(text[2]), "%s: %s", tr("Arma"), k_effects[i].weapon);
  snprintf(text[3], sizeof(text[3]), "%s", tr(state.awake ? "Almas em dobro nesta fase" : state.off ? "Desligado nas opções" : "Só aparece quando você tiver a arma"));

  float x, y, w, h, sx, sy;
  video_game_rect(&x, &y, &w, &h, &sx, &sy);
  const float s = fmaxf(1.0f, floorf(h / 360.0f)), line = video_font_height(s), pad = 5 * s;
  const TextStyle *const styles[LINES] = {&theme_gold, &theme_white, &theme_white, state.awake ? &theme_lcd_text : &theme_dim};
  float wide = 0;
  for (int k = 0; k < LINES; k++) wide = fmaxf(wide, video_text_width_styled(s, styles[k], text[k]));
  const float bw = wide + pad * 2, bh = line * LINES + pad * 2 - 4 * s, bx = floorf(x + (w - bw) * 0.5f), by = floorf(y + 2 * s);
  theme_lcd(bx, by, bw, bh, s);
  for (int k = 0; k < LINES; k++)
    video_draw_text_styled(floorf(bx + (bw - video_text_width_styled(s, styles[k], text[k])) * 0.5f), by + pad + line * (float)k, s, styles[k], text[k]);
}

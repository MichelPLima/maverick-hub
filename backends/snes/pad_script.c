/* Controle por script do SNES: ver pad_script.h. */
#include "pad_script.h"

#include <stdint.h>

/* LakeSnes (vem com o snesrecomp). */
#include "snes.h"

#include "input/pad_script.h"

extern Snes *snesrecomp_get_snes(void);

static int s_frame;

static const char *const k_buttons[12] = {"B",    "Y",     "SELECT", "START", "UP", "DOWN",
                                          "LEFT", "RIGHT", "A",      "X",     "L",  "R"};

bool snes_pad_script_parse(const char *text) { return pad_script_parse(text, k_buttons, 12); }
bool snes_pad_script_load(const char *path) { return pad_script_load(path, k_buttons, 12); }
int snes_pad_script_count(void) { return pad_script_count(); }
void snes_pad_script_set_frame(int n) { s_frame = n; }

void snes_pad_script_apply(void) {
  Snes *snes = snesrecomp_get_snes();
  if (!pad_script_count() || !snes) return;
  uint32_t held = pad_script_held(++s_frame);
  for (int btn = 0; btn < 12; btn++) snes_setButtonState(snes, 1, btn, (held >> btn) & 1);
}

/* Ver mmx5_save.h. */
#include "mmx5_save.h"

#include <stdio.h>
#include <string.h>

#include "app/progress.h"
#include "mmx5_ram.h"
#include "mmx5_start.h"
#include "ui/i18n.h"

#define HOUR (60u * 60u * 60u) /* em quadros */

static char s_path[1200];
static bool s_auto;
static enum { UNKNOWN, NOTHING, SOME } s_seen; /* o que havia no quadro anterior */
static uint8_t s_last[MMX5_BLOCK];

static ProgressFile file(void) {
  static char text[MMX5_BLOCK][8];
  static const char *names[MMX5_BLOCK];
  static uint8_t keeps[MMX5_BLOCK]; /* o que só aparece, nunca some: jogo novo guarda o arquivo antigo */
  for (int i = 0; i < MMX5_BLOCK; i++) {
    snprintf(text[i], sizeof(text[i]), "b%03X", (unsigned)i);
    names[i] = text[i];
  }
  memset(&keeps[MMX5_B_HEARTS], 0xFF, 4);
  keeps[MMX5_B_TANKS + 1] = 0xF0;
  keeps[MMX5_B_BOSSES] = keeps[MMX5_B_ULTIMATE] = keeps[MMX5_B_CAPSULES] = 0xFF;
  keeps[MMX5_B_ZERO] = 0x10;
  return (ProgressFile){"mmx5", MMX5_BLOCK, names, keeps};
}

void mmx5_save_init(const char *path) {
  snprintf(s_path, sizeof(s_path), "%s", path);
  s_seen = UNKNOWN;
}

void mmx5_save_set_auto(bool on) { s_auto = on; }
void mmx5_save_reset(void) { s_seen = UNKNOWN; }

bool mmx5_save_after_frame(const Psx *p) {
  const uint8_t state = xps_u8(p, X5_ENGINE);
  if (state < X5_STATE_BASE || state > X5_STATE_SCENE) {
    s_seen = UNKNOWN;
    return false;
  }
  uint8_t now[MMX5_BLOCK];
  if (!mmx5_progress_read(p, now)) {
    if (s_seen == UNKNOWN) s_seen = NOTHING;
    return false;
  }
  const bool changed = s_seen == NOTHING || (s_seen == SOME && memcmp(now, s_last, sizeof(now)) != 0);
  memcpy(s_last, now, sizeof(now));
  s_seen = SOME;
  if (!changed || !s_auto) return false;
  ProgressFile f = file();
  return progress_write(&f, s_path, now);
}

static int bits(unsigned v) {
  int n = 0;
  for (; v; v >>= 1) n += v & 1;
  return n;
}

int mmx5_save_list(SavedGame *out, int max) {
  uint8_t v[MMX5_BLOCK];
  ProgressFile f = file();
  if (max < 1 || !progress_read(&f, s_path, v)) return 0;
  const uint32_t time = v[MMX5_B_TIME] | v[MMX5_B_TIME + 1] << 8 | v[MMX5_B_TIME + 2] << 16 | (uint32_t)v[MMX5_B_TIME + 3] << 24;
  out->id = 0;
  snprintf(out->label, sizeof(out->label), "Carregar jogo salvo");
  snprintf(out->summary, sizeof(out->summary), tr("%d de 8 chefes, %d corações, %d sub-tanques, faltam %d horas."),
           bits(v[MMX5_B_BOSSES]), bits(v[MMX5_B_HEARTS] | v[MMX5_B_HEARTS + 1] << 8), bits(v[MMX5_B_TANKS + 1] & 0x30u),
           (int)((time + HOUR - 1) / HOUR));
  return 1;
}

bool mmx5_save_load(int id) {
  uint8_t v[MMX5_BLOCK];
  ProgressFile f = file();
  if (id != 0 || !progress_read(&f, s_path, v)) return false;
  s_seen = UNKNOWN;
  mmx5_start(v, 0, -1, 0, 0);
  return true;
}

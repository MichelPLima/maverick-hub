/* Ver mmx4_save.h. */
#include "mmx4_save.h"

#include <stdio.h>
#include <string.h>

#include "app/progress.h"
#include "mmx4_ram.h"
#include "mmx4_start.h"
#include "ui/i18n.h"

#define KEYS_AT 9
#define FIELDS (KEYS_AT + 32)

static const char *k_names[FIELDS] = {"character", "max_hp", "arm",      "armor",       "bosses",
                                      "story",     "hearts", "upgrades", "secret_armor"};
/* O que só aparece, nunca some: jogo novo guarda o arquivo antigo. */
static const uint8_t k_keeps[FIELDS] = {0, 0, 0, 0x0F, 0xFF, 0, 0xFF, 0xF0, 0xFF};
static char s_key_names[32][12];

static char s_path[2][1200];
static bool s_auto, s_valid;
static Mmx4Progress s_last;

static ProgressFile file(void) {
  for (int i = 0; i < 32; i++) {
    snprintf(s_key_names[i], sizeof(s_key_names[i]), "key_%02d_%s", i / 2, i & 1 ? "hi" : "lo");
    k_names[KEYS_AT + i] = s_key_names[i];
  }
  return (ProgressFile){"mmx4", FIELDS, k_names, k_keeps};
}

static void pack(const Mmx4Progress *g, uint8_t *v) {
  const uint8_t head[KEYS_AT] = {g->character, g->max_hp, g->arm, g->armor, g->bosses, g->story,
                                 (uint8_t)g->upgrades, (uint8_t)(g->upgrades >> 8), g->secret_armor};
  memcpy(v, head, sizeof(head));
  for (int i = 0; i < 16; i++) {
    v[KEYS_AT + i * 2] = (uint8_t)g->keys[i];
    v[KEYS_AT + i * 2 + 1] = (uint8_t)(g->keys[i] >> 8);
  }
}

static bool read(int who, Mmx4Progress *g) {
  uint8_t v[FIELDS];
  ProgressFile f = file();
  if (!progress_read(&f, s_path[who], v)) return false;
  *g = (Mmx4Progress){v[0], v[1], v[2], v[3], v[4], v[5], (uint16_t)(v[6] | v[7] << 8), {0}, v[8]};
  for (int i = 0; i < 16; i++) g->keys[i] = (uint16_t)(v[KEYS_AT + i * 2] | v[KEYS_AT + i * 2 + 1] << 8);
  return g->character == who;
}

void mmx4_save_init(const char *path) {
  const char *dot = strrchr(path, '.');
  int stem = dot ? (int)(dot - path) : (int)strlen(path);
  snprintf(s_path[0], sizeof(s_path[0]), "%s", path);
  if (path[0]) snprintf(s_path[1], sizeof(s_path[1]), "%.*s-zero%s", stem, path, path + stem);
  else s_path[1][0] = 0;
  s_valid = false;
}

void mmx4_save_set_auto(bool on) { s_auto = on; }
void mmx4_save_reset(void) { s_valid = false; }

bool mmx4_save_after_frame(const Psx *p) {
  /* Da base em diante (3 a 11), nos dois quadros: um jogo novo zera o
   * progresso antes, e a demonstração do título roda com 0. */
  const uint8_t state = x4_u8(p, X4_ENGINE);
  if (state < 3 || state > 11) {
    s_valid = false;
    return false;
  }
  Mmx4Progress now;
  memset(&now, 0, sizeof(now));
  mmx4_progress_read(p, &now);
  bool changed = s_valid && memcmp(&now, &s_last, sizeof(now)) != 0;
  s_last = now;
  s_valid = true;
  if (!changed || !s_auto || now.character > 1) return false;
  uint8_t v[FIELDS];
  pack(&now, v);
  ProgressFile f = file();
  return progress_write(&f, s_path[now.character], v);
}

static int bits(unsigned v) {
  int n = 0;
  for (; v; v >>= 1) n += v & 1;
  return n;
}

int mmx4_save_list(SavedGame *out, int max) {
  int n = 0;
  for (int who = 0; who < 2 && n < max; who++) {
    Mmx4Progress g;
    if (!read(who, &g)) continue;
    SavedGame *s = &out[n++];
    s->id = who;
    snprintf(s->label, sizeof(s->label), "%s", who ? "Carregar o jogo do Zero" : "Carregar o jogo do X");
    int bosses = bits(g.bosses), hearts = bits(g.upgrades & 0xFF), tanks = bits(g.upgrades >> 12 & 3);
    if (who)
      snprintf(s->summary, sizeof(s->summary), tr("%d de 8 chefes, %d corações, %d sub-tanques."), bosses, hearts,
               tanks);
    else
      snprintf(s->summary, sizeof(s->summary), tr("%d de 8 chefes, %d corações, %d sub-tanques, %d peças da armadura."),
               bosses, hearts, tanks, bits(g.armor & 0x0F));
  }
  return n;
}

bool mmx4_save_load(int who) {
  Mmx4Progress g;
  if (who < 0 || who > 1 || !read(who, &g)) return false;
  s_valid = false;
  mmx4_start(&g, -1, 0, 0);
  return true;
}

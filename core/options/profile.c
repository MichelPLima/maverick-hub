/* Modo Original / Remaster: ver profile.h. */
#include "options/profile.h"

#include <stdio.h>
#include <string.h>

const char *const profile_values[] = {"original", "remaster", "custom", NULL};
const char *const profile_labels[] = {"Original", "Remaster", "Personalizado", NULL};

/* Chave que começa com ponto vale para cada jogo ("mmx1.widescreen"), ou só
 * para o jogo only; num jogo sem a opção ela não faz nada.
 * original NULL: o modo Original não olha nem muda (não tem efeito sozinha). */
static const struct {
  const char *key, *original, *remaster, *only;
} k_items[] = {
    {"video.interpolation", "off", "on"},
    {"video.sprite_unlimited", "off", "on"},
    {".widescreen", "off", "on"},
    {".widescreen.items", NULL, "on"},
    {".fast_load", "off", "on", "mmx4"},
    {".fast_load", "off", "on", "mmx5"},
    {".fast_load", "off", "on", "mmx6"},
    {".autosave", "off", "on"},
    {".weapon_wheel", "off", "on"},
    {".visual.glow", "off", "normal"},
    {".visual.glow_world", "off", "on"},
    {".visual.charge_aura", "off", "on"},
    {".visual.dash_trail", "off", "on"},
    {".visual.scene_light", "off", "on"},
    {".visual.glow_scenery", "off", "on"},
    {".visual.depth", "off", "on"},
    {".visual.x_shadow", "off", "on"},
};
#define ITEM_COUNT (int)(sizeof(k_items) / sizeof(k_items[0]))

#define KEY_MAX 96

/* Chave k do item i no jogo g; false: não há (as gerais só existem uma vez). */
static bool item_key(int i, const char *const *ids, int g, char *key) {
  const char *k = k_items[i].key;
  if (k[0] != '.' && g > 0) return false;
  if (k_items[i].only && strcmp(k_items[i].only, ids[g]) != 0) return false;
  snprintf(key, KEY_MAX, "%s%s", k[0] == '.' ? ids[g] : "", k);
  return true;
}

/* Valor de agora, com o padrão de quem lê a opção: só ".widescreen.items"
 * começa ligada. */
static const char *item_value(const Options *o, int i, const char *key) {
  return options_get(o, key, k_items[i].original ? k_items[i].original : k_items[i].remaster);
}

static bool matches(const Options *o, const char *const *ids, int n, Profile p) {
  char key[KEY_MAX];
  for (int g = 0; g < n; g++)
    for (int i = 0; i < ITEM_COUNT; i++) {
      const char *want = p == PROFILE_REMASTER ? k_items[i].remaster : k_items[i].original;
      if (want && item_key(i, ids, g, key) && strcmp(item_value(o, i, key), want) != 0) return false;
    }
  return true;
}

Profile profile_current(const Options *o, const char *const *ids, int n) {
  if (matches(o, ids, n, PROFILE_ORIGINAL)) return PROFILE_ORIGINAL;
  return matches(o, ids, n, PROFILE_REMASTER) ? PROFILE_REMASTER : PROFILE_CUSTOM;
}

bool profile_has_custom(const Options *o) { return options_get_bool(o, "custom.saved", false); }

Profile profile_next(const Options *o, const char *const *ids, int n) {
  switch (profile_current(o, ids, n)) {
  case PROFILE_ORIGINAL: return PROFILE_REMASTER;
  case PROFILE_REMASTER: return profile_has_custom(o) ? PROFILE_CUSTOM : PROFILE_ORIGINAL;
  default: return PROFILE_ORIGINAL;
  }
}

void profile_apply(const Options *o, const char *const *ids, int n, Profile p, ProfileSet set, void *user) {
  bool from_custom = profile_current(o, ids, n) == PROFILE_CUSTOM;
  if (p == PROFILE_CUSTOM && (from_custom || !profile_has_custom(o))) return;
  char key[KEY_MAX], saved[KEY_MAX + 8], value[64];
  for (int g = 0; g < n; g++)
    for (int i = 0; i < ITEM_COUNT; i++) {
      if (!item_key(i, ids, g, key)) continue;
      snprintf(saved, sizeof(saved), "custom.%s", key);
      snprintf(value, sizeof(value), "%s", item_value(o, i, key));
      if (from_custom) set(saved, value, user);
      const char *want = p == PROFILE_CUSTOM     ? options_get(o, saved, NULL)
                         : p == PROFILE_REMASTER ? k_items[i].remaster
                                                 : k_items[i].original;
      if (want && strcmp(value, want) != 0) set(key, want, user);
    }
  if (from_custom) set("custom.saved", "on", user);
}

/* Alguma escolha do jogo g já foi gravada? */
static bool touched(const Options *o, const char *const *ids, int g) {
  char key[KEY_MAX];
  for (int i = 0; i < ITEM_COUNT; i++)
    if (k_items[i].key[0] == '.' && item_key(i, ids, g, key) && options_get(o, key, NULL)) return true;
  return false;
}

bool profile_join(const Options *o, const char *const *ids, int n, ProfileSet set, void *user) {
  const char *old[16], *fresh[16];
  int old_n = 0, fresh_n = 0;
  for (int g = 0; g < n && g < 16; g++) {
    if (touched(o, ids, g)) old[old_n++] = ids[g];
    else fresh[fresh_n++] = ids[g];
  }
  if (!old_n || !fresh_n || !matches(o, old, old_n, PROFILE_REMASTER)) return false;
  char key[KEY_MAX];
  for (int g = 0; g < fresh_n; g++)
    for (int i = 0; i < ITEM_COUNT; i++)
      if (item_key(i, fresh, g, key)) set(key, k_items[i].remaster, user);
  return true;
}

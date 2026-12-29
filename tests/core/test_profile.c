/* Testes do modo Original / Remaster (core/options/profile). */
#include <string.h>

#include "options/profile.h"
#include "test_main.h"

static const char *const k_ids[] = {"mmx3", "mmx4"};

static void set(const char *key, const char *value, void *user) { options_set((Options *)user, key, value); }
static bool on(const Options *o, const char *key) { return strcmp(options_get(o, key, "off"), "on") == 0; }

static void test_modes(void) {
  Options *o = options_create();
  CHECK(profile_current(o, k_ids, 2) == PROFILE_ORIGINAL);
  profile_apply(o, k_ids, 2, PROFILE_REMASTER, set, o);
  CHECK(profile_current(o, k_ids, 2) == PROFILE_REMASTER);
  CHECK(on(o, "mmx3.widescreen") && on(o, "mmx4.widescreen") && on(o, "video.interpolation"));
  /* Só o X4 tem carregamento rápido. */
  CHECK(on(o, "mmx4.fast_load") && options_get(o, "mmx3.fast_load", NULL) == NULL);
  /* Uma escolha à mão: Personalizado, que volta depois do Original. */
  options_set(o, "mmx4.widescreen", "off");
  CHECK(profile_current(o, k_ids, 2) == PROFILE_CUSTOM);
  profile_apply(o, k_ids, 2, PROFILE_ORIGINAL, set, o);
  CHECK(profile_current(o, k_ids, 2) == PROFILE_ORIGINAL && !on(o, "mmx3.widescreen"));
  profile_apply(o, k_ids, 2, PROFILE_CUSTOM, set, o);
  CHECK(on(o, "mmx3.widescreen") && !on(o, "mmx4.widescreen") && on(o, "mmx4.fast_load"));
  options_free(o);
}

/* O arquivo é de antes do X4 entrar no hub. */
static void test_join(void) {
  Options *o = options_create();
  CHECK(!profile_join(o, k_ids, 2, set, o)); /* nada gravado: tudo original */
  profile_apply(o, k_ids, 1, PROFILE_REMASTER, set, o);
  CHECK(profile_join(o, k_ids, 2, set, o));
  CHECK(profile_current(o, k_ids, 2) == PROFILE_REMASTER);
  CHECK(!profile_join(o, k_ids, 2, set, o));
  options_free(o);

  o = options_create();
  options_set(o, "mmx3.widescreen", "on"); /* Personalizado: o novo começa desligado */
  CHECK(!profile_join(o, k_ids, 2, set, o));
  CHECK(!on(o, "mmx4.widescreen"));
  options_free(o);
}

int main(void) {
  test_modes();
  test_join();
  return TEST_RESULT();
}

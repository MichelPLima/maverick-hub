/* Apresentação comum aos laços dos consoles: ver frontend.h. */
#include "app/frontend.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio/audio.h"
#include "host/host.h"
#include "input/touch.h"
#include "ui/i18n.h"
#include "ui/perf_hud.h"
#include "ui/remap.h"
#include "util/png.h"
#include "video/video.h"

static Remap s_remap;
static Slots s_slots;

/* --- opções ---------------------------------------------------------------------- */

void fe_apply_video(const Options *o) {
  VideoSettings vs;
  memset(&vs, 0, sizeof(vs));
  vs.filter = (VideoFilter)options_get_choice(o, "video.filter", video_filter_names, VIDEO_FILTER_NEAREST);
  vs.aspect = (VideoAspect)options_get_choice(o, "video.aspect", video_aspect_names, VIDEO_ASPECT_SQUARE);
  vs.color = (VideoColor)options_get_choice(o, "video.color", video_color_names, VIDEO_COLOR_ORIGINAL);
  vs.integer_scale = options_get_bool(o, "video.integer_scale", false);
  vs.curvature = options_get_bool(o, "video.crt_curvature", false);
  video_set_settings(&vs);
}

void fe_apply_common(Frontend *fe, const char *key) {
  if (strncmp(key, "video.", 6) == 0) fe_apply_video(fe->eff);
  if (strcmp(key, "video.fullscreen") == 0) host_set_fullscreen(options_get_bool(fe->eff, key, false));
  if (strcmp(key, "audio.volume") == 0) audio_set_volume(options_get_int(fe->eff, key, 100));
  if (strcmp(key, "input.touch") == 0) touch_init(fe->eff);
  if (strcmp(key, "video.perf_hud") == 0) perf_hud_set_enabled(options_get_bool(fe->eff, key, false));
  if (strcmp(key, "ui.language") == 0) i18n_set(options_get(fe->eff, key, "auto"));
}

static void save_file(Frontend *fe) { fe->dirty = !fe->path || !options_save(fe->file, fe->path); }

void fe_sync_profile(Frontend *fe) {
  options_set(fe->eff, PROFILE_KEY, profile_values[profile_current(fe->eff, fe->game_ids, fe->game_count)]);
}

void fe_set_option(Frontend *fe, const char *key, const char *value) {
  options_set(fe->file, key, value);
  options_set(fe->eff, key, value);
  if (fe->batch) return;
  fe_sync_profile(fe);
  save_file(fe);
}

typedef struct ProfileChange {
  Frontend *fe;
  FrontendApply apply;
} ProfileChange;

static void on_profile_set(const char *key, const char *value, void *user) {
  ProfileChange *c = (ProfileChange *)user;
  fe_set_option(c->fe, key, value);
  if (c->apply) c->apply(c->fe, key);
}

void fe_set_profile(Frontend *fe, Profile p, FrontendApply apply) {
  ProfileChange c = {fe, apply};
  fe->batch = true;
  profile_apply(fe->eff, fe->game_ids, fe->game_count, p, on_profile_set, &c);
  fe->batch = false;
  fe_sync_profile(fe);
  save_file(fe);
  fprintf(stderr, "modo %s\n", options_get(fe->eff, PROFILE_KEY, ""));
}

void fe_join_profile(Frontend *fe) {
  ProfileChange c = {fe, NULL};
  fe->batch = true;
  bool changed = profile_join(fe->file, fe->game_ids, fe->game_count, on_profile_set, &c);
  fe->batch = false;
  if (changed) save_file(fe);
}

void fe_change_option(Frontend *fe, const char *key, const char *value, FrontendApply apply) {
  if (strcmp(key, PROFILE_KEY) != 0) {
    fe_set_option(fe, key, value);
    if (apply) apply(fe, key);
    return;
  }
  Profile now = (Profile)options_get_choice(fe->eff, PROFILE_KEY, profile_values, PROFILE_ORIGINAL), p = PROFILE_ORIGINAL;
  while (p < PROFILE_CUSTOM && strcmp(profile_values[p], value) != 0) p = (Profile)(p + 1);
  /* Sem escolhas guardadas, o Personalizado é pulado. */
  if (p == PROFILE_CUSTOM && !profile_has_custom(fe->eff))
    p = now == PROFILE_ORIGINAL ? PROFILE_REMASTER : PROFILE_ORIGINAL;
  fe_set_profile(fe, p, apply);
}

void fe_cycle_choice(Frontend *fe, const char *key, const char *const *names, int count, int def) {
  int cur = options_get_choice(fe->eff, key, names, def);
  fe_set_option(fe, key, names[(cur + 1) % count]);
  fe_apply_video(fe->eff);
  fprintf(stderr, "%s = %s\n", key, options_get(fe->eff, key, ""));
}

void fe_toggle_fullscreen(Frontend *fe) {
  host_set_fullscreen(!host_is_fullscreen());
  fe_set_option(fe, "video.fullscreen", host_is_fullscreen() ? "on" : "off");
}

int fe_state_slot(const Frontend *fe) {
  int n = options_get_int(fe->eff, fe->slot_key, 1) - 1;
  return n < 0 || n >= SLOTS_COUNT ? 0 : n;
}

/* --- telas ------------------------------------------------------------------------- */

static void set_binding(const char *key, const char *value, void *user) {
  Frontend *fe = (Frontend *)user;
  fe_set_option(fe, key, value);
  hub_input_load_bindings(fe->eff);
}

void fe_open_remap(Frontend *fe) {
  remap_open(&s_remap);
  fe->screen = FE_SCREEN_REMAP;
}

void fe_open_slots(Frontend *fe, bool saving) {
  memset(&s_slots, 0, sizeof(s_slots));
  s_slots.saving = saving;
  s_slots.current = s_slots.cursor = fe_state_slot(fe);
  fe->slots.view(&s_slots);
  fe->screen = FE_SCREEN_SLOTS;
}

void fe_close_screen(Frontend *fe) {
  hub_input_capture_stop();
  fe->screen = FE_SCREEN_NONE;
}

bool fe_screen_action(Frontend *fe, InputAction a) {
  float px = 0, py = 0;
  int pw = 0, ph = 0;
  if (a == INPUT_ACTION_POINTER) {
    touch_pointer(&px, &py);
    host_drawable_size(&pw, &ph);
  }
  if (fe->screen == FE_SCREEN_REMAP) {
    bool done = a == INPUT_ACTION_POINTER ? remap_pointer(&s_remap, px, py, pw, ph, set_binding, fe)
                                          : remap_handle(&s_remap, a, set_binding, fe);
    if (done) fe_close_screen(fe);
    return false;
  }
  SlotsEvent ev = a == INPUT_ACTION_POINTER ? slots_pointer(&s_slots, px, py, pw, ph) : slots_handle(&s_slots, a);
  if (ev == SLOTS_EVENT_BACK) fe_close_screen(fe);
  if (ev != SLOTS_EVENT_PICK) return false;
  int slot = s_slots.cursor;
  if (!(s_slots.saving ? fe->slots.save(slot) : fe->slots.load(slot))) {
    s_slots.confirm = false;
    s_slots.notice = s_slots.saving ? "Não deu para salvar o estado." : "Não deu para carregar o estado.";
    return false;
  }
  char n[4];
  snprintf(n, sizeof(n), "%d", slot + 1);
  fe_set_option(fe, fe->slot_key, n);
  fe_close_screen(fe);
  return true;
}

void fe_screen_draw(Frontend *fe, int fb_w, int fb_h) {
  if (fe->screen == FE_SCREEN_REMAP) {
    remap_tick(&s_remap);
    remap_draw(&s_remap, fb_w, fb_h);
  } else if (fe->screen == FE_SCREEN_SLOTS) {
    slots_draw(&s_slots, fb_w, fb_h);
  }
}

/* --- fim ------------------------------------------------------------------------------ */

void fe_window_shot(const char *path, int fb_w, int fb_h) {
  uint8_t *buf = (uint8_t *)malloc((size_t)fb_w * (size_t)fb_h * 4);
  if (buf && video_read_screen(buf, fb_w, fb_h)) png_write_rgba(path, buf, fb_w, fb_h);
  free(buf);
}

bool fe_test_menu_shot(int fb_w, int fb_h) {
  static long loops;
  const char *spec = getenv("MMX_MENU_SHOT"), *colon = spec ? strchr(spec, ':') : NULL;
  if (!colon || ++loops != atol(spec)) return false;
  fe_window_shot(colon + 1, fb_w, fb_h);
  return true;
}

void fe_test_option_at(Frontend *fe, const char *spec, long frame, FrontendApply apply) {
  const char *at = spec ? spec : getenv("MMX_OPTION_AT");
  while (at && *at) {
    long f = strtol(at, NULL, 10);
    const char *colon = strchr(at, ':'), *end = strchr(at, ',');
    if (!colon) break;
    size_t kvn = end ? (size_t)(end - colon - 1) : strlen(colon + 1);
    char kv[128];
    snprintf(kv, sizeof(kv), "%.*s", (int)kvn, colon + 1);
    char *eq = strchr(kv, '=');
    if (f == frame && eq) {
      *eq = 0;
      options_set(fe->eff, kv, eq + 1);
      apply(fe, kv);
      fprintf(stderr, "teste: quadro %ld: %s = %s\n", frame, kv, eq + 1);
    }
    at = end ? end + 1 : NULL;
  }
}

void fe_shutdown(Frontend *fe, bool headless) {
  if (fe->dirty && fe->path && !options_save(fe->file, fe->path))
    fprintf(stderr, "não foi possível gravar as opções em %s\n", fe->path);
  audio_shutdown();
  if (!headless) video_shutdown();
  hub_input_shutdown();
  host_shutdown();
  options_free(fe->file);
  options_free(fe->eff);
  fe->file = fe->eff = NULL;
}

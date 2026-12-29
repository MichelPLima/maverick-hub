/*
 * Laço dos jogos de PlayStation: ver psx_game.h.
 *
 * O console roda no código gerado do disco (ou no interpretador), sempre com o
 * mesmo estado, e a apresentação é a do core: vídeo com filtros, som, menu,
 * lugares de save state e rebobinar.
 */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app/state_slots.h"
#include "audio/audio.h"
#include "host/host.h"
#include "input/input.h"
#include "input/pad_script.h"
#include "input/touch.h"
#include "psx_disc.h"
#include "psx_game.h"
#include "psx_scene.h"
#include "ui/perf_hud.h"
#include "ui/remap.h"
#include "ui/save_icon.h"
#include "ui/wheel.h"
#include "util/fs.h"
#include "util/png.h"
#include "util/sha256.h"
#include "util/state_ring.h"
#include "video/video.h"

#define FRAME_RATE ((double)PSX_CPU_HZ / PSX_FRAME_CYCLES)
#define REWIND_STEP 2                /* quadros entre dois estados */
#define REWIND_ARENA (96u << 20)
#define CARD_QUIET 30                /* quadros sem gravação até o cartão ir para o arquivo */
#define STATE_MAGIC "MHPS"
#define IMAGE_MAX (640 * 512)

static const PsxGame *s_game;
static Psx *s_psx;
static uint32_t s_image[IMAGE_MAX];
static int s_w = 320, s_h = 240;
static uint32_t s_held[IMAGE_MAX]; /* 120 fps: o quadro anterior */
static int s_held_w, s_held_h;     /* 0: não há */
static uint32_t s_serial;          /* quadro do jogo em s_image */
static bool s_fresh;               /* o jogo mostrou um quadro novo nesta volta */

#define LOG(...) (fprintf(stderr, "%s: ", s_game->id), fprintf(stderr, __VA_ARGS__))

/* --- memory card -------------------------------------------------------------------- */

static char s_card_path[1200];
static int s_card_wait; /* quadros até gravar; 0: nada a gravar */

static void card_changed(int slot) {
  if (slot == 0) s_card_wait = CARD_QUIET;
}

static void card_open(bool headless) {
  s_psx->card_present[0] = true;
  s_psx->card_present[1] = false;
  psx_card_format(s_psx->card[0]);
  s_card_wait = 0;
  /* Testes: MMX_CARD troca o arquivo; headless, só com ela. */
  const char *env = getenv("MMX_CARD");
  if (env) snprintf(s_card_path, sizeof(s_card_path), "%s", env);
  else if (headless) s_card_path[0] = 0;
  else snprintf(s_card_path, sizeof(s_card_path), "%s%s-card.mcr", host_pref_path(), s_game->id);
  if (!s_card_path[0] || !fs_exists(s_card_path)) return;
  size_t n = 0;
  uint8_t *data = fs_read_all(s_card_path, &n, PSX_CARD_SIZE);
  if (data && n == PSX_CARD_SIZE) memcpy(s_psx->card[0], data, n);
  else LOG("memory card inválido em %s; usando um vazio\n", s_card_path);
  free(data);
}

/* O cartão é gravado em vários pedaços: espera o jogo terminar. */
static void card_flush(bool now) {
  if (!s_card_wait || (--s_card_wait > 0 && !now)) return;
  s_card_wait = 0;
  if (!s_card_path[0]) return;
  /* Grava ao lado e troca no fim: um arquivo pela metade não apaga o antigo. */
  char tmp[1210];
  snprintf(tmp, sizeof(tmp), "%s.tmp", s_card_path);
  if (fs_write_all(tmp, s_psx->card[0], PSX_CARD_SIZE) && fs_rename(tmp, s_card_path)) save_icon_show();
  else LOG("não foi possível gravar o memory card em %s\n", s_card_path);
}

/* --- estados --------------------------------------------------------------------------- */

typedef struct StateHead {
  char magic[4];
  uint32_t version, size, side; /* side: bytes de PsxGame.side_save, depois do estado */
} StateHead;

static int s_hold; /* quadros sem trocar a imagem: a primeira depois de carregar não tem margens */

static void after_load(const uint8_t *side) {
  psx_scene_reset(s_psx);
  s_held_w = 0;
  if (s_game->after_load) s_game->after_load(s_psx, side);
}

static bool state_load(const uint8_t *data, size_t size) {
  StateHead h;
  if (!data || size < sizeof(h)) return false;
  memcpy(&h, data, sizeof(h));
  if (memcmp(h.magic, STATE_MAGIC, 4) != 0 || h.version != PSX_STATE_VERSION || h.size != PSX_SAVE_BYTES ||
      size != sizeof(h) + PSX_SAVE_BYTES + h.side)
    return false;
  memcpy(s_psx, data + sizeof(h), PSX_SAVE_BYTES);
  bool side = h.side && h.side == s_game->side_size;
  after_load(side ? data + sizeof(h) + PSX_SAVE_BYTES : NULL);
  s_hold = !s_psx->host.scene ? 0 : side ? 1 : 2;
  return true;
}

static uint8_t *state_blob(size_t *size) {
  StateHead h = {{0}, PSX_STATE_VERSION, (uint32_t)PSX_SAVE_BYTES, (uint32_t)s_game->side_size};
  memcpy(h.magic, STATE_MAGIC, 4);
  *size = sizeof(h) + PSX_SAVE_BYTES + s_game->side_size;
  uint8_t *b = (uint8_t *)malloc(*size);
  if (!b) return NULL;
  memcpy(b, &h, sizeof(h));
  memcpy(b + sizeof(h), s_psx, PSX_SAVE_BYTES);
  if (h.side) s_game->side_save(b + sizeof(h) + PSX_SAVE_BYTES);
  return b;
}

static bool slot_save(int slot) {
  char place[48];
  bool known = s_game->place && s_game->place(s_psx, place, sizeof(place));
  size_t size;
  uint8_t *b = state_blob(&size);
  bool ok = state_slots_write(slot, b, size, s_image, s_w, s_h, 272, 240, known ? place : NULL);
  free(b);
  if (ok) save_icon_show();
  return ok;
}

static bool slot_load(int slot) {
  size_t size = 0;
  uint8_t *b = state_slots_read(slot, &size, 16u << 20);
  bool ok = state_load(b, size);
  free(b);
  return ok;
}

/* --- rebobinar --------------------------------------------------------------------------- */

static StateRing *s_ring;
static int s_ring_wait;

static void rewind_set(bool on) {
  if (on == (s_ring != NULL)) return;
  s_ring_wait = 0;
  if (on) s_ring = state_ring_create(PSX_SAVE_BYTES + s_game->side_size, REWIND_ARENA);
  else {
    state_ring_free(s_ring);
    s_ring = NULL;
  }
}
static void rewind_clear(void) {
  if (s_ring) state_ring_clear(s_ring);
  s_ring_wait = 0;
}
static float rewind_seconds(void) {
  int n = s_ring ? state_ring_count(s_ring) : 0;
  return n ? (float)((n - 1) * REWIND_STEP) / 60.0f : 0.0f;
}

/* As duas telas do jogo na VRAM mudam inteiras a cada quadro e o jogo as
 * redesenha: ficam de fora do estado do rebobinar. */
static void blank_rect(uint16_t *vram, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
  if (w < 256 || h < 200 || x + w > PSX_VRAM_W) return;
  for (uint32_t i = 0; i < h; i++) memset(vram + ((y + i) % PSX_VRAM_H) * PSX_VRAM_W + x, 0, w * 2);
}
static void rewind_push(void) {
  if (!s_ring || ++s_ring_wait < REWIND_STEP) return;
  s_ring_wait = 0;
  uint8_t *b = state_ring_next(s_ring);
  memcpy(b, s_psx, PSX_SAVE_BYTES);
  uint16_t *vram = (uint16_t *)(void *)(b + offsetof(Psx, vram));
  const PsxGpu *g = &s_psx->gpu;
  int w, h;
  psx_gpu_display_size(s_psx, &w, &h);
  blank_rect(vram, g->disp_x, g->disp_y, (uint32_t)w, (uint32_t)h);
  if (g->clip_x1 > g->clip_x0 && g->clip_y1 > g->clip_y0)
    blank_rect(vram, (uint32_t)g->clip_x0, (uint32_t)g->clip_y0, (uint32_t)(g->clip_x1 - g->clip_x0 + 1),
               (uint32_t)(g->clip_y1 - g->clip_y0 + 1));
  if (s_game->side_size) s_game->side_save(b + PSX_SAVE_BYTES);
  state_ring_commit(s_ring, PSX_SAVE_BYTES + s_game->side_size, 0);
}
static bool rewind_pop(void) {
  const uint8_t *b = s_ring ? state_ring_top(s_ring, NULL, NULL) : NULL;
  if (!b) return false;
  memcpy(s_psx, b, PSX_SAVE_BYTES);
  after_load(s_game->side_size ? b + PSX_SAVE_BYTES : NULL);
  state_ring_drop(s_ring);
  s_ring_wait = 0;
  return true;
}

/* --- entrada -------------------------------------------------------------------------------- */

/* Botões do controle do SNES (o mapeamento do hub) nas mesmas posições. */
static uint16_t pad_buttons(void) {
  static const uint8_t k_map[SNES_BUTTON_COUNT] = {
      [SNES_B] = PSX_CROSS,     [SNES_Y] = PSX_SQUARE, [SNES_SELECT] = PSX_SELECT, [SNES_START] = PSX_START,
      [SNES_UP] = PSX_UP,       [SNES_DOWN] = PSX_DOWN, [SNES_LEFT] = PSX_LEFT,    [SNES_RIGHT] = PSX_RIGHT,
      [SNES_A] = PSX_CIRCLE,    [SNES_X] = PSX_TRIANGLE, [SNES_L] = PSX_L1,        [SNES_R] = PSX_R1,
  };
  uint16_t snes = hub_input_snes_buttons(), out = 0;
  for (int b = 0; b < SNES_BUTTON_COUNT; b++)
    if (snes >> b & 1) out |= (uint16_t)(1u << k_map[b]);
  if (hub_input_bind_down(INPUT_BIND_L2)) out |= 1u << PSX_L2;
  if (hub_input_bind_down(INPUT_BIND_R2)) out |= 1u << PSX_R2;
  return out;
}

/* --- partida --------------------------------------------------------------------------------- */

static PsxDisc *s_disc;
static PsxBlockFn *s_table;

static void tty(const char *text) { fputs(text, stderr); }

/* O código gerado só vale para o executável de que veio. */
static bool exe_matches(const char *exe) {
  uint8_t *data = (uint8_t *)malloc(PSX_RAM_SIZE + 0x800), digest[SHA256_DIGEST_SIZE];
  char hex[SHA256_HEX_SIZE] = "";
  uint32_t n = data ? psx_disc_file(s_psx, exe, NULL, data, PSX_RAM_SIZE + 0x800) : 0;
  if (n) {
    sha256(data, n, digest);
    sha256_to_hex(digest, hex);
  }
  free(data);
  return strcmp(hex, s_game->gen_exe_sha256) == 0;
}

static bool boot(const AppRun *run) {
  if (!s_psx) s_psx = (Psx *)calloc(1, sizeof(Psx));
  if (!s_psx) return false;
  memset(&s_psx->host, 0, sizeof(s_psx->host));
  s_psx->host.tty = tty;
  s_psx->host.card_changed = card_changed;
  card_open(run->headless);
  psx_reset(s_psx);
  s_disc = psx_disc_open(run->rom_path);
  if (!s_disc) {
    LOG("não foi possível abrir o disco %s\n", run->rom_path);
    return false;
  }
  s_psx->host.read_sector = psx_disc_read;
  s_psx->host.user = s_disc;
  s_psx->host.sectors = psx_disc_sectors(s_disc);
  char exe[64];
  if (!psx_boot_disc(s_psx, exe, sizeof(exe))) {
    LOG("o disco não tem um executável\n");
    return false;
  }
  bool native = s_game->gen_register && !run->interpreted;
  if (native && !exe_matches(exe)) {
    LOG("o código gerado não é do %s deste disco\n", exe);
    native = false;
  }
  const size_t table_size = PSX_RAM_SIZE / 4 * sizeof(PsxBlockFn);
  if (!s_table) s_table = (PsxBlockFn *)malloc(table_size);
  if (!s_table) return false;
  memset(s_table, 0, table_size);
  if (native) s_game->gen_register(s_table);
  if (s_game->install) s_game->install(s_table);
  s_psx->host.native = s_table;
  LOG("%s, %s\n", exe, native ? "código recompilado" : "interpretado");
  return true;
}

/* --- laço --------------------------------------------------------------------------------------- */

/* --- widescreen e 120 fps --------------------------------------------------------------------- */

static bool s_interp;        /* video.interpolation (120 fps) */
static bool s_interp_shots;  /* --interp-shot: o quadro do meio é feito mesmo sem a opção */
static bool s_wide;          /* <id>.widescreen */
static bool s_fast_load;     /* <id>.fast_load */
static int s_wide_fixed;     /* <id>.widescreen.extra: pixels de cada lado; -1: pela janela */

/* 120 fps só faz sentido numa tela de 100 Hz ou mais (ou sem vsync). */
static bool interp_display_ok(void) { return host_display_hz() >= 100 || !host_vsync(); }

/* Pixels a mais de cada lado para preencher a janela (ou o fixo da opção).
 * Os 320 pixels de largura são 4:3 com 240 linhas: pixel quadrado. */
static int wide_margin(bool headless) {
  if (!s_wide || !s_game->set_view) return 0;
  int e = s_wide_fixed;
  if (e < 0 && headless) e = 53; /* 16:9 */
  if (e < 0) {
    int fw, fh;
    host_drawable_size(&fw, &fh);
    e = fh > 0 ? (int)(((float)fw * PSX_SCREEN_H / (float)fh - PSX_SCREEN_W) * 0.5f) : 0;
  }
  return e < 0 ? 0 : e > PSX_MARGIN_MAX ? PSX_MARGIN_MAX : e;
}

static void update_view(bool headless) {
  static int margin;
  static bool mid;
  bool want_mid = s_interp_shots || (s_interp && !headless && interp_display_ok());
  int want = wide_margin(headless);
  if (!s_game->set_view || (want == margin && want_mid == mid && (s_psx->host.scene || (!want && !want_mid)))) return;
  if (want != margin) s_held_w = 0;
  margin = want;
  mid = want_mid;
  s_game->set_view(s_psx, margin, mid);
}

static void apply_option(Frontend *fe, const char *key) {
  fe_apply_common(fe, key);
  if (strcmp(key, "game.rewind") == 0) rewind_set(options_get_bool(fe->eff, key, false));
  if (strcmp(key, "video.interpolation") == 0) s_interp = options_get_bool(fe->eff, key, false);
  size_t n = strlen(s_game->id);
  if (strncmp(key, s_game->id, n) != 0 || key[n] != '.') return;
  if (strcmp(key + n + 1, "widescreen") == 0) {
    s_wide = options_get_bool(fe->eff, key, false);
    /* Ligado numa janela estreita: alarga a janela para 16:9. */
    if (s_wide && wide_margin(false) < 32) {
      int fw, fh;
      host_drawable_size(&fw, &fh);
      host_set_window_size(fh * 16 / 9, fh);
    }
  } else if (strcmp(key + n + 1, "fast_load") == 0) {
    s_fast_load = options_get_bool(fe->eff, key, false);
  } else if (s_game->apply_option) {
    s_game->apply_option(fe->eff, key);
  }
}

/* --- carregamento rápido ------------------------------------------------------------------------ */

/* Com a opção, as telas de carga passam adiantadas: enquanto o jogo lê dados
 * em silêncio, os quadros rodam sem esperar a tela, até o tempo de uma
 * atualização. Para o jogo nada muda: são os mesmos quadros. */
static Uint64 s_shown; /* quando a última tela foi mostrada */
static bool hurry(void) {
  const int16_t *a = s_psx->host.audio;
  bool quiet = true;
  for (int i = 0; i < s_psx->host.audio_frames * 2 && quiet; i++) quiet = a[i] < 16 && a[i] > -16;
  return s_fast_load && quiet && psx_cd_loading(s_psx) &&
         (SDL_GetPerformanceCounter() - s_shown) * 1000 < SDL_GetPerformanceFrequency() * 13;
}

/* A imagem do quadro, em s_image; a de antes vai para s_held. */
static void grab_image(void) {
  if (s_hold > 0) {
    s_hold--;
    return;
  }
  if (s_psx->host.scene) {
    memcpy(s_held, s_image, (size_t)(s_w * s_h) * sizeof(uint32_t));
    s_held_w = s_w;
    s_held_h = s_h;
  } else {
    s_held_w = 0;
  }
  uint32_t serial = psx_scene_serial(s_psx);
  s_fresh = serial != s_serial;
  s_serial = serial;
  int w, h;
  psx_gpu_display_size(s_psx, &w, &h);
  psx_scene_image(s_psx, PSX_VIEW_FULL, s_image, &s_w, &s_h);
  /* Todo modo de vídeo ocupa a mesma largura na TV: 4:3 com 240 linhas. */
  float lines = h > 288 ? (float)h * 0.5f : (float)h;
  float par = 320.0f / (float)w * ((float)h / lines);
  video_set_pixel_aspect(par, par);
}

/* Testes: MMX_REWIND_AT="a-b,..." segura o rebobinar nas voltas a a b. */
static bool rewind_test(long loop) {
  for (const char *s = getenv("MMX_REWIND_AT"); s && *s;) {
    long a, b;
    if (sscanf(s, "%ld-%ld", &a, &b) == 2 && loop >= a && loop <= b) return true;
    s = strchr(s, ',');
    if (s) s++;
  }
  return false;
}

/* Testes: MMX_RAM_POKE="quadro:endereço:valor,..." e
 * MMX_RAM_HOLD="endereço:valor,..." escrevem bytes da RAM (hexa). */
static void test_ram(long frame) {
  for (const char *s = getenv("MMX_RAM_POKE"); s && *s;) {
    long f;
    unsigned a, v;
    if (sscanf(s, "%ld:%x:%x", &f, &a, &v) == 3 && f == frame) s_psx->ram[a & (PSX_RAM_SIZE - 1)] = (uint8_t)v;
    s = strchr(s, ',');
    if (s) s++;
  }
  for (const char *s = getenv("MMX_RAM_HOLD"); s && *s;) {
    unsigned a, v;
    if (sscanf(s, "%x:%x", &a, &v) == 2) s_psx->ram[a & (PSX_RAM_SIZE - 1)] = (uint8_t)v;
    s = strchr(s, ',');
    if (s) s++;
  }
}

/* Testes: MMX_STATE_AT="s:N[:lugar],l:M[:lugar]" salva e carrega estados. */
static void test_states(Frontend *fe, long frame) {
  for (const char *at = getenv("MMX_STATE_AT"); at && *at;) {
    char *end;
    long f = strtol(at + 2, &end, 10);
    int slot = *end == ':' ? atoi(end + 1) - 1 : fe_state_slot(fe);
    if (f == frame && (at[0] == 's' || at[0] == 'l'))
      LOG("teste: quadro %ld: %s estado: %s\n", frame, at[0] == 's' ? "salvar" : "carregar",
          (at[0] == 's' ? slot_save(slot) : slot_load(slot)) ? "ok" : "falhou");
    at = strchr(at, ',');
    if (at) at++;
  }
}

typedef struct Loop {
  const AppRun *run;
  Frontend *fe;
  bool running;
  AppResult result;
} Loop;

static void menu_action(Loop *l, InputAction a) {
  Frontend *fe = l->fe;
  MenuResult r;
  if (a == INPUT_ACTION_POINTER) {
    float px, py;
    int pw, ph;
    touch_pointer(&px, &py);
    host_drawable_size(&pw, &ph);
    r = menu_pointer(&fe->menu, px, py, fe->eff, pw, ph);
  } else {
    r = menu_handle(&fe->menu, a, fe->eff);
  }
  if (r.event == MENU_EVENT_CHANGED) fe_change_option(fe, r.changed_key, r.changed_value, apply_option);
  if (r.event == MENU_EVENT_BACK) fe->menu_open = false;
  if (r.event != MENU_EVENT_ACTION) return;
  switch (r.action) {
  case ACTION_RESUME: fe->menu_open = false; break;
  case ACTION_HUB: l->result = APP_TO_HUB; l->running = false; break;
  case ACTION_QUIT: l->running = false; break;
  case ACTION_REMAP: fe_open_remap(fe); break;
  case ACTION_SAVE_STATE:
  case ACTION_LOAD_STATE: fe_open_slots(fe, r.action == ACTION_SAVE_STATE); break;
  default: break;
  }
}

static void handle_action(Loop *l, InputAction a) {
  Frontend *fe = l->fe;
  bool global = a == INPUT_ACTION_QUIT || a == INPUT_ACTION_FULLSCREEN || a == INPUT_ACTION_SCREENSHOT;
  if (fe->menu_open && !global) {
    if (!fe->screen) menu_action(l, a);
    else if (fe_screen_action(fe, a)) fe->menu_open = false;
    return;
  }
  if (a >= INPUT_ACTION_WEAPON_0 && a <= INPUT_ACTION_WEAPON_9 && s_game->wheel_select)
    s_game->wheel_select(s_psx, (int)a - INPUT_ACTION_WEAPON_0);
  switch (a) {
  case INPUT_ACTION_MENU:
  case INPUT_ACTION_PAUSE:
    if (l->run->headless) break;
    fe->menu_open = true;
    fe->menu.notice = NULL;
    menu_reset(&fe->menu);
    card_flush(true); /* o app pode ser encerrado daqui */
    break;
  case INPUT_ACTION_QUIT: l->running = false; break;
  case INPUT_ACTION_FULLSCREEN: fe_toggle_fullscreen(fe); break;
  case INPUT_ACTION_SCREENSHOT: {
    char path[1200];
    snprintf(path, sizeof(path), "%s%s_%04d.png", host_pref_path(), s_game->id, fe->shot_counter++);
    png_write_rgba(path, s_image, s_w, s_h);
    break;
  }
  case INPUT_ACTION_SAVE_STATE: slot_save(fe_state_slot(fe)); break;
  case INPUT_ACTION_LOAD_STATE: slot_load(fe_state_slot(fe)); break;
  case INPUT_ACTION_SUBTANK:
    if (s_game->wheel_select) s_game->wheel_select(s_psx, PSX_WHEEL_TANK);
    break;
  case INPUT_ACTION_NEXT_FILTER:
    fe_cycle_choice(fe, "video.filter", video_filter_names, VIDEO_FILTER_COUNT, VIDEO_FILTER_NEAREST);
    break;
  case INPUT_ACTION_NEXT_ASPECT:
    fe_cycle_choice(fe, "video.aspect", video_aspect_names, VIDEO_ASPECT_COUNT, VIDEO_ASPECT_SQUARE);
    break;
  default: break;
  }
}

/* Menu aberto: o jogo para e só a tela é redesenhada. */
static void draw_menu(Loop *l) {
  Frontend *fe = l->fe;
  int fw, fh;
  host_drawable_size(&fw, &fh);
  video_begin(fw, fh);
  if (fe->screen) fe_screen_draw(fe, fw, fh);
  else menu_draw(&fe->menu, fe->eff, fw, fh);
  touch_draw(fw, fh);
  video_end();
  if (fe_test_menu_shot(fw, fh)) l->running = false;
  host_present();
  host_wait_frame(FRAME_RATE);
}

/* Qual imagem vai na parte i das vezes que o quadro é mostrado. */
static void upload_image(bool twice, bool second_half) {
  static uint32_t middle[IMAGE_MAX];
  int w = s_w, h = s_h;
  const uint32_t *img = s_image;
  if (twice && !second_half && s_held_w) {
    img = s_held;
    w = s_held_w;
    h = s_held_h;
  } else if (twice && second_half && s_held_w && s_fresh) {
    psx_scene_image(s_psx, PSX_VIEW_MID, middle, &w, &h);
    img = middle;
  }
  video_upload_game(img, w, h, w);
}

static void present(Loop *l, long frame, bool rewinding) {
  const AppRun *run = l->run;
  /* Numa tela múltipla de 60 Hz com vsync, cada quadro vai k vezes e a troca
   * de buffers dá o ritmo; nas outras, o relógio.
   *
   * 120 fps: a sequência na tela é ..., quadro F-1, meio entre F-1 e F,
   * quadro F, ... Custa meio quadro de atraso, como no SNES. */
  int k = host_vsync_multiple(FRAME_RATE);
  const bool twice = s_interp && !rewinding && s_psx->host.scene && (k >= 2 || (k == 0 && interp_display_ok()));
  const int presents = k >= 1 ? k : twice ? 2 : 1;
  const bool menu_test = getenv("MMX_MENU_TEST") != NULL; /* testes: o menu por cima, sem parar */
  for (int i = 0; i < presents; i++) {
    const bool first_of_image = i == 0 || (twice && i == presents / 2);
    if (first_of_image) upload_image(twice, i >= presents / 2);
    int fw, fh;
    host_drawable_size(&fw, &fh);
    video_begin(fw, fh);
    if (s_game->wheel_draw) s_game->wheel_draw(s_psx);
    if (menu_test) menu_draw(&l->fe->menu, l->fe->eff, fw, fh);
    save_icon_draw();
    if (rewinding) rewind_icon_draw(rewind_seconds());
    touch_draw(fw, fh);
    perf_hud_draw(fw, fh);
    video_end();
    if (i == presents - 1)
      for (int s = 0; s < run->window_shot_n; s++)
        if (run->window_shots[s].frame == frame) fe_window_shot(run->window_shots[s].path, fw, fh);
    host_present();
    perf_hud_present(first_of_image);
    host_wait_frame(FRAME_RATE * presents);
  }
}

static void perf_report(long frame, double emu_ms, double rewind_ms) {
  static double emu, rew;
  static int n;
  emu += emu_ms;
  rew += rewind_ms;
  if (++n < 600) return;
  LOG("perf: quadro %ld: emulação %.2f ms, rebobinar %.2f ms (%d estados, %.1f MB, %.0f s)\n", frame, emu / n, rew / n,
      s_ring ? state_ring_count(s_ring) : 0, s_ring ? (double)state_ring_bytes(s_ring) / 1048576.0 : 0.0,
      rewind_seconds());
  emu = rew = 0;
  n = 0;
}

static void loop(Loop *l) {
  static const char *const k_buttons[PSX_BUTTON_COUNT] = {"SELECT", "L3", "R3", "START", "UP", "RIGHT",
                                                          "DOWN",   "LEFT", "L2", "R2",  "L1", "R1",
                                                          "TRIANGLE", "CIRCLE", "CROSS", "SQUARE"};
  const AppRun *run = l->run;
  Frontend *fe = l->fe;
  long frame = run->start_frame, turns = 0;
  bool menu_was_open = false;
  const double tick_ms = 1000.0 / (double)SDL_GetPerformanceFrequency();
  if (run->pad_path && !pad_script_count() && !pad_script_load(run->pad_path, k_buttons, PSX_BUTTON_COUNT)) {
    l->result = APP_ERROR;
    return;
  }
  while (l->running) {
    touch_set_context(fe->menu_open ? TOUCH_CONTEXT_MENU : TOUCH_CONTEXT_GAME);
    touch_set_wheel(s_game->wheel_enabled && s_game->wheel_enabled());
    touch_set_rewind(s_ring != NULL);
    InputAction actions[32];
    int n = host_poll(actions, 32);
    for (int i = 0; i < n; i++) handle_action(l, actions[i]);
    if (!l->running) break;
    if (fe->menu_open) {
      menu_was_open = true;
      draw_menu(l);
      continue;
    }
    if (menu_was_open) { /* o som parou com o menu: o anel volta no nível certo */
      menu_was_open = false;
      audio_resync();
    }
    fe_test_option_at(fe, run->option_at, frame, apply_option);
    update_view(run->headless);

    bool held = !run->headless && hub_input_rewind();
    bool rewinding = s_ring && (rewind_test(turns) || held) && rewind_pop();
    uint16_t buttons = run->headless || rewinding ? 0 : pad_buttons();
    if (s_ring && held) buttons &= 0xFFFFu ^ (1u << PSX_L2); /* o mesmo gatilho, no padrão */
    if (pad_script_count()) buttons = (uint16_t)pad_script_held((int)frame + 1);
    s_psx->buttons[0] = buttons;
    turns++;
    if (s_game->wheel_update && !rewinding) {
      float wx = 0, wy = 0;
      if (!run->headless) hub_input_right_stick(&wx, &wy);
      int slot = wheel_test(frame, &wx, &wy);
      if (slot >= 0) s_game->wheel_select(s_psx, slot);
      s_game->wheel_update(s_psx, wx, wy);
    }

    Uint64 t0 = SDL_GetPerformanceCounter();
    psx_run_frame(s_psx);
    if (rewinding) psx_run_frame(s_psx); /* as duas telas foram apagadas: esta já tem a imagem */
    grab_image();
    Uint64 t1 = SDL_GetPerformanceCounter();
    if (!rewinding) {
      frame++;
      if (s_game->after_frame) s_game->after_frame(s_psx);
      test_ram(frame);
      rewind_push();
      card_flush(false);
    }
    Uint64 t2 = SDL_GetPerformanceCounter();
    if (getenv("MMX_STATE_AT")) test_states(fe, frame);
    for (int i = 0; i < run->save_state_n && !rewinding; i++)
      if (run->save_states[i].frame == frame) {
        size_t size;
        uint8_t *b = state_blob(&size);
        if (!b || !fs_write_all(run->save_states[i].path, b, size)) l->result = APP_ERROR;
        free(b);
      }
    for (int i = 0; i < run->shot_n && !rewinding; i++)
      if (run->shots[i].frame == frame) png_write_rgba(run->shots[i].path, s_image, s_w, s_h);
    for (int i = 0; i < run->interp_shot_n && !rewinding; i++)
      if (run->interp_shots[i].frame == frame) {
        static uint32_t middle[IMAGE_MAX];
        int w, h;
        psx_scene_image(s_psx, PSX_VIEW_MID, middle, &w, &h);
        png_write_rgba(run->interp_shots[i].path, middle, w, h);
      }

    static const int16_t k_silence[2 * 2048] = {0};
    if (rewinding || !hurry()) {
      int samples = s_psx->host.audio_frames;
      audio_push(rewinding ? k_silence : s_psx->host.audio, samples, 44100.0);
      if (!run->headless) present(l, frame, rewinding);
      s_shown = SDL_GetPerformanceCounter();
    }
    double emu_ms = (double)(t1 - t0) * tick_ms;
    perf_hud_frame(emu_ms);
    if (run->perf) perf_report(frame, emu_ms, (double)(t2 - t1) * tick_ms);
    if (frame == run->exit_frame) break;
    if (getenv("MMX_TO_HUB_AT") && frame == atol(getenv("MMX_TO_HUB_AT"))) { /* testes */
      l->result = APP_TO_HUB;
      break;
    }
  }
}

AppResult psx_app_run(const PsxGame *game, const AppRun *run) {
  Frontend *fe = run->fe;
  Loop l = {run, fe, true, APP_QUIT};
  s_game = game;
  if (!boot(run)) {
    psx_disc_close(s_disc);
    s_disc = NULL;
    return APP_ERROR;
  }
  /* Testes: MMX_STATE_DIR (terminada em barra) troca a pasta dos estados;
   * headless, só com ela, para não mexer nos do usuário. */
  const char *dir = getenv("MMX_STATE_DIR");
  state_slots_init(dir ? dir : run->headless ? "" : host_pref_path(), game->id);
  fe->slots = (FrontendSlots){state_slots_view, slot_save, slot_load};
  snprintf(fe->slot_key, sizeof(fe->slot_key), "%s.state_slot", game->id);
  fe->menu_open = false;
  remap_set_psx(true);
  perf_hud_set_enabled(options_get_bool(fe->eff, "video.perf_hud", false));
  perf_hud_set_display_hz(host_display_hz());
  s_interp = options_get_bool(fe->eff, "video.interpolation", false);
  s_interp_shots = run->interp_shot_n > 0;
  char key[96];
  snprintf(key, sizeof(key), "%s.widescreen", game->id);
  s_wide = options_get_bool(fe->eff, key, false);
  snprintf(key, sizeof(key), "%s.widescreen.extra", game->id);
  s_wide_fixed = options_get_int(fe->eff, key, -1);
  snprintf(key, sizeof(key), "%s.fast_load", game->id);
  s_fast_load = options_get_bool(fe->eff, key, false);
  s_held_w = 0;
  s_serial = 0;
  s_hold = 0;
  rewind_clear();
  rewind_set(options_get_bool(fe->eff, "game.rewind", false));
  if (game->init) game->init(s_psx, fe->eff);
  if (run->load_state) {
    size_t size = 0;
    uint8_t *b = fs_read_all(run->load_state, &size, 16u << 20);
    bool ok = state_load(b, size);
    free(b);
    if (!ok) {
      LOG("estado inválido: %s\n", run->load_state);
      l.running = false;
      l.result = APP_ERROR;
    }
  }
  loop(&l);
  if (game->leave) game->leave();
  psx_scene_config(s_psx, 0, false, NULL);
  card_flush(true);
  rewind_set(false);
  remap_set_psx(false);
  video_set_pixel_aspect(1.0f, 8.0f / 7.0f);
  psx_disc_close(s_disc);
  s_disc = NULL;
  return l.result;
}

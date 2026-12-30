/*
 * Mega Man X5 no hub. O console, o laço e a apresentação são de
 * backends/psx; aqui ficam o menu do jogo e o que depende dos endereços dele
 * (docs/context/mmx5-motor.md).
 */
#include "mmx5_game.h"

#include <stdio.h>
#include <string.h>

#include "app/psx_game.h"
#include "mmx5_glow.h"
#include "mmx5_install.h"
#include "mmx5_ram.h"
#include "mmx5_rom_toml.h"
#include "mmx5_rumble.h"
#include "mmx5_save.h"
#include "mmx5_start.h"
#include "mmx5_training.h"
#include "mmx_diff.h"
#include "video/glow_fx.h"
#include "xps_diff.h"
#include "xps_wheel.h"

#ifdef MMX5_HAS_GEN
extern const PsxGenCode mmx5_gen_code;
#endif

static const char *const k_off_on[] = {"off", "on", NULL};
static const char *const k_no_yes[] = {"Não", "Sim", NULL};

static const MenuItem k_menu[] = {
    {MENU_ITEM_HEADER, "Jogo", NULL, NULL, NULL, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Dificuldade", "mmx5.difficulty", mmx_diff_values, mmx_diff_labels, MMX_DIFF_DEFAULT, 0, NULL},
    {MENU_ITEM_HEADER, "Melhorias", NULL, NULL, NULL, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Widescreen", "mmx5.widescreen", k_off_on, k_no_yes, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "120 fps", "video.interpolation", k_off_on, k_no_yes, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Carregamento rápido", "mmx5.fast_load", k_off_on, k_no_yes, 0, 0, NULL,
     "As telas de \"Now Loading\" passam bem mais depressa."},
    {MENU_ITEM_CHOICE, "Salvamento automático", "mmx5.autosave", k_off_on, k_no_yes, 0, 0, NULL,
     "Grava o progresso ao pegar um item e ao terminar uma fase."},
    {MENU_ITEM_CHOICE, "Roda de armas", "mmx5.weapon_wheel", k_off_on, k_no_yes, 0, 0, NULL,
     "Analógico direito: troca de arma e usa sub-tanque sem pausar."},
    {MENU_ITEM_HEADER, "Aprimoramentos visuais", NULL, NULL, NULL, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Brilho dos tiros", "mmx5.visual.glow", glow_level_values, glow_level_labels, 0, 0, NULL,
     "Os tiros do X e o sabre do Zero brilham com a própria cor e deixam rastro."},
    {MENU_ITEM_CHOICE, "Brilho dos inimigos", "mmx5.visual.glow_world", k_off_on, k_no_yes, 0, 0, NULL,
     "Tiros dos inimigos, explosões e itens também brilham."},
    {MENU_ITEM_CHOICE, "Aura da carga", "mmx5.visual.charge_aura", k_off_on, k_no_yes, 0, 0, NULL,
     "Enquanto o tiro carrega, o X brilha em volta na cor da carga."},
    {MENU_ITEM_CHOICE, "Luz no cenário", "mmx5.visual.scene_light", k_off_on, k_no_yes, 0, 0, NULL,
     "Tiros, carga e explosões iluminam o cenário em volta."},
    {MENU_ITEM_CHOICE, "Cenário que brilha", "mmx5.visual.glow_scenery", k_off_on, k_no_yes, 0, 0, NULL,
     "Lava, fios e luzes do cenário brilham em algumas fases."},
    {MENU_ITEM_CHOICE, "Profundidade", "mmx5.visual.depth", k_off_on, k_no_yes, 0, 0, NULL,
     "O fundo distante fica suave e enevoado, como se estivesse longe."},
    {MENU_ITEM_CHOICE, "Sombra do personagem", "mmx5.visual.x_shadow", k_off_on, k_no_yes, 0, 0, NULL,
     "Tiros e explosões por perto projetam a sombra do X ou do Zero no cenário."},
};

/* --- opções ------------------------------------------------------------------- */

static void set_hud(const Options *o) {
  xps_view_set_hud_edge(strcmp(options_get(o, "mmx5.widescreen.hud", "edge"), "center") != 0);
}

static void init(Psx *p, const Options *o) {
  xps_view_after_load(p, NULL);
  xps_view_set_bars(options_get_bool(o, "mmx5.widescreen.bars", true));
  set_hud(o);
  xps_diff_set(options_get(o, "mmx5.difficulty", "normal"));
  xps_wheel_reset();
  xps_wheel_set_enabled(options_get_bool(o, "mmx5.weapon_wheel", false));
}

/* De volta ao hub: a próxima partida começa do zero. */
static void leave(void) {
  xps_wide_set(0);
  xps_wheel_set_enabled(false);
}

static void after_load(Psx *p, const uint8_t *side) {
  xps_view_after_load(p, side);
  mmx5_save_reset();
  xps_wheel_reset();
  xps_rumble_reset();
}

static bool place(const Psx *p, char *text, size_t n) {
  static const char *const k_stages[] = {
      "Opening",      "Grizzly Slash", "Dark Dizzy",   "Duff McWhalen", "Mattrex",      "Squid Adler", "Izzy Glow", "Axle the Red",
      "The Skiver",   "Dynamo",        "Dynamo",       NULL,            "Zero Space 4", NULL,          NULL,        NULL,
      "Zero Space 1", "Zero Space 2",  "Zero Space 3", NULL,            NULL,           NULL,          "Training"};
  uint32_t stage = xps_u8(p, X5_STAGE), state = xps_u8(p, X5_ENGINE);
  if (state < 7 || state > X5_PLAYING || stage >= sizeof(k_stages) / sizeof(k_stages[0]) || !k_stages[stage]) return false;
  snprintf(text, n, "%s", k_stages[stage]);
  return true;
}

static void apply_option(const Options *o, const char *key) {
  const char *k = key + 5; /* depois de "mmx5." */
  if (strcmp(k, "widescreen.bars") == 0) xps_view_set_bars(options_get_bool(o, key, true));
  if (strcmp(k, "widescreen.hud") == 0) set_hud(o);
  if (strcmp(k, "weapon_wheel") == 0) xps_wheel_set_enabled(options_get_bool(o, key, false));
  if (strcmp(k, "difficulty") == 0) xps_diff_set(options_get(o, key, "normal"));
}

static void set_view(Psx *p, int margin, bool mid, bool marks) {
  xps_view_set(p, margin, mid, marks);
  xps_wide_set(margin);
}

static void after_frame(Psx *p) { xps_rumble_after_frame(p); }

static void install(PsxBlockFn *table) {
  mmx5_install(table);
  mmx5_training_install(table);
}

static PsxGame s_game = {
    .id = "mmx5",
    .title = "Mega Man X5",
    .install = install,
    .init = init,
    .leave = leave,
    .apply_option = apply_option,
    .set_view = set_view,
    .side_save = xps_view_side_save,
    .after_load = after_load,
    .wheel_enabled = xps_wheel_enabled,
    .wheel_update = xps_wheel_update,
    .wheel_select = xps_wheel_select,
    .wheel_draw = xps_wheel_draw,
    .place = place,
    .rumble_set_enabled = xps_rumble_set_enabled,
    .after_frame = after_frame,
    .save_init = mmx5_save_init,
    .save_set_auto = mmx5_save_set_auto,
    .save_after_frame = mmx5_save_after_frame,
    .save_list = mmx5_save_list,
    .save_load = mmx5_save_load,
    .busy = mmx5_start_busy,
    .drive = mmx5_start_drive,
    .cancel = mmx5_start_cancel,
    .training = &g_mmx5_training,
    .glow = &g_mmx5_glow,
};

static AppResult run(const AppRun *r) {
#ifdef MMX5_HAS_GEN
  s_game.gen_code = &mmx5_gen_code;
#endif
  s_game.side_size = xps_view_side_size();
  xps_rumble_game(&g_mmx5_rumble);
  return psx_app_run(&s_game, r);
}

const SnesGame g_mmx5_game = {
    .id = "mmx5",
    .title = "Mega Man X5",
    .rom_toml = k_mmx5_rom_toml,
    .menu = k_menu,
    .menu_count = (int)(sizeof(k_menu) / sizeof(k_menu[0])),
    .run = run,
    .check_patch = psx_app_check_patch,
    .training_info = &g_mmx5_training.info,
};

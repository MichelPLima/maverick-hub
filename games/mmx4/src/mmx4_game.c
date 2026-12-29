/*
 * Mega Man X4 no hub. O console, o laço e a apresentação são de
 * backends/psx; aqui ficam o menu do jogo e o que depende dos endereços dele
 * (docs/context/mmx4-motor.md).
 */
#include "mmx4_game.h"

#include <stdio.h>
#include <string.h>

#include "app/psx_game.h"
#include "mmx4_glow.h"
#include "mmx4_install.h"
#include "mmx4_ram.h"
#include "mmx4_rom_toml.h"
#include "mmx4_rumble.h"
#include "mmx4_save.h"
#include "mmx4_start.h"
#include "mmx4_training.h"
#include "mmx4_wheel_view.h"
#include "mmx_diff.h"
#include "video/glow_fx.h"

#ifdef MMX4_HAS_GEN
void mmx4_gen_register(PsxBlockFn *t);
extern const PsxGenCode mmx4_gen_code;
#endif

/* --- menu --------------------------------------------------------------------- */

static const char *const k_off_on[] = {"off", "on", NULL};
static const char *const k_no_yes[] = {"Não", "Sim", NULL};

static const MenuItem k_menu[] = {
    {MENU_ITEM_HEADER, "Jogo", NULL, NULL, NULL, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Dificuldade", "mmx4.difficulty", mmx_diff_values, mmx_diff_labels, MMX_DIFF_DEFAULT, 0, NULL},
    {MENU_ITEM_HEADER, "Melhorias", NULL, NULL, NULL, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Widescreen", "mmx4.widescreen", k_off_on, k_no_yes, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "120 fps", "video.interpolation", k_off_on, k_no_yes, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Carregamento rápido", "mmx4.fast_load", k_off_on, k_no_yes, 0, 0, NULL,
     "As telas de \"Now Loading\" passam bem mais depressa."},
    {MENU_ITEM_CHOICE, "Salvamento automático", "mmx4.autosave", k_off_on, k_no_yes, 0, 0, NULL,
     "Grava o progresso ao pegar um item e ao vencer um chefe."},
    {MENU_ITEM_CHOICE, "Roda de armas", "mmx4.weapon_wheel", k_off_on, k_no_yes, 0, 0, NULL,
     "Analógico direito: troca de arma e usa sub-tanque sem pausar."},
    {MENU_ITEM_HEADER, "Aprimoramentos visuais", NULL, NULL, NULL, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Brilho dos tiros", "mmx4.visual.glow", glow_level_values, glow_level_labels, 0, 0, NULL,
     "Os tiros do X e o sabre do Zero brilham com a própria cor e deixam rastro."},
    {MENU_ITEM_CHOICE, "Brilho dos inimigos", "mmx4.visual.glow_world", k_off_on, k_no_yes, 0, 0, NULL,
     "Tiros dos inimigos, explosões e itens também brilham."},
    {MENU_ITEM_CHOICE, "Aura da carga", "mmx4.visual.charge_aura", k_off_on, k_no_yes, 0, 0, NULL,
     "Enquanto o tiro carrega, o X brilha em volta na cor da carga."},
    {MENU_ITEM_CHOICE, "Luz no cenário", "mmx4.visual.scene_light", k_off_on, k_no_yes, 0, 0, NULL,
     "Tiros, carga e explosões iluminam o cenário em volta."},
    {MENU_ITEM_CHOICE, "Cenário que brilha", "mmx4.visual.glow_scenery", k_off_on, k_no_yes, 0, 0, NULL,
     "Lava, fios e luzes do cenário brilham em algumas fases."},
    {MENU_ITEM_CHOICE, "Profundidade", "mmx4.visual.depth", k_off_on, k_no_yes, 0, 0, NULL,
     "O fundo distante fica suave e enevoado, como se estivesse longe."},
    {MENU_ITEM_CHOICE, "Sombra do personagem", "mmx4.visual.x_shadow", k_off_on, k_no_yes, 0, 0, NULL,
     "Tiros e explosões por perto projetam a sombra do X ou do Zero no cenário."},
};

/* --- opções ------------------------------------------------------------------- */

static void set_hud(const Options *o) {
  mmx4_view_set_hud_edge(strcmp(options_get(o, "mmx4.widescreen.hud", "edge"), "center") != 0);
}

static void init(Psx *p, const Options *o) {
  mmx4_view_after_load(p, NULL);
  mmx4_view_set_bars(options_get_bool(o, "mmx4.widescreen.bars", true));
  set_hud(o);
  mmx4_diff_set(options_get(o, "mmx4.difficulty", "normal"));
  mmx4_wheel_reset();
  mmx4_wheel_set_enabled(options_get_bool(o, "mmx4.weapon_wheel", false));
}

/* De volta ao hub: a próxima partida começa do zero. */
static void leave(void) {
  mmx4_wide_set(0);
  mmx4_wheel_set_enabled(false);
}

static void after_load(Psx *p, const uint8_t *side) {
  mmx4_view_after_load(p, side);
  mmx4_wheel_reset();
  mmx4_rumble_reset();
  mmx4_save_reset();
}

static bool place(const Psx *p, char *text, size_t n) {
  static const char *const k_last[4] = {"Memorial Hall", "Space Port", "Final Weapon 1", "Final Weapon 2"};
  int stage = x4_u8(p, X4_STAGE), engine = x4_u8(p, X4_ENGINE);
  if (engine < 4 || engine > 6 || stage > 12) return false;
  const char *where = !stage ? "Sky Lagoon" : stage <= 8 ? mmx4_bosses[stage - 1] : k_last[stage - 9];
  snprintf(text, n, "%s", where);
  return true;
}

static void apply_option(const Options *o, const char *key) {
  const char *k = key + 5; /* depois de "mmx4." */
  if (strcmp(k, "widescreen.bars") == 0) mmx4_view_set_bars(options_get_bool(o, key, true));
  if (strcmp(k, "widescreen.hud") == 0) set_hud(o);
  if (strcmp(k, "weapon_wheel") == 0) mmx4_wheel_set_enabled(options_get_bool(o, key, false));
  if (strcmp(k, "difficulty") == 0) mmx4_diff_set(options_get(o, key, "normal"));
}

static void set_view(Psx *p, int margin, bool mid, bool marks) {
  mmx4_view_set(p, margin, mid, marks);
  mmx4_wide_set(margin);
}

static void after_frame(Psx *p) { mmx4_rumble_after_frame(p); }

static PsxGame s_game = {
    .id = "mmx4",
    .title = "Mega Man X4",
    .install = mmx4_install,
    .init = init,
    .leave = leave,
    .apply_option = apply_option,
    .set_view = set_view,
    .side_save = mmx4_view_side_save,
    .after_load = after_load,
    .wheel_enabled = mmx4_wheel_enabled,
    .wheel_update = mmx4_wheel_update,
    .wheel_select = mmx4_wheel_select,
    .wheel_draw = mmx4_wheel_draw,
    .place = place,
    .rumble_set_enabled = mmx4_rumble_set_enabled,
    .after_frame = after_frame,
    .save_init = mmx4_save_init,
    .save_set_auto = mmx4_save_set_auto,
    .save_after_frame = mmx4_save_after_frame,
    .save_list = mmx4_save_list,
    .save_load = mmx4_save_load,
    .busy = mmx4_start_busy,
    .drive = mmx4_start_drive,
    .cancel = mmx4_start_cancel,
    .training = &g_mmx4_training,
    .glow = &g_mmx4_glow,
};

static AppResult run(const AppRun *r) {
#ifdef MMX4_HAS_GEN
  s_game.gen_register = mmx4_gen_register;
  s_game.gen_code = &mmx4_gen_code;
#endif
  s_game.side_size = mmx4_view_side_size();
  return psx_app_run(&s_game, r);
}

const SnesGame g_mmx4_game = {
    .id = "mmx4",
    .title = "Mega Man X4",
    .rom_toml = k_mmx4_rom_toml,
    .menu = k_menu,
    .menu_count = (int)(sizeof(k_menu) / sizeof(k_menu[0])),
    .run = run,
    .check_patch = psx_app_check_patch,
    .training_info = &g_mmx4_training.info,
    .has_save = true,
};

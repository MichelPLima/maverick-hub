/*
 * Mega Man X5 no hub. O console, o laço e a apresentação são de
 * backends/psx; aqui ficam o menu do jogo e o que depende dos endereços dele
 * (docs/context/mmx5-motor.md).
 */
#include "mmx5_game.h"

#include "app/psx_game.h"
#include "mmx5_rom_toml.h"

#ifdef MMX5_HAS_GEN
extern const PsxGenCode mmx5_gen_code;
#endif

static const char *const k_off_on[] = {"off", "on", NULL};
static const char *const k_no_yes[] = {"Não", "Sim", NULL};

static const MenuItem k_menu[] = {
    {MENU_ITEM_HEADER, "Melhorias", NULL, NULL, NULL, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Carregamento rápido", "mmx5.fast_load", k_off_on, k_no_yes, 0, 0, NULL,
     "As telas de \"Now Loading\" passam bem mais depressa."},
};

static PsxGame s_game = {
    .id = "mmx5",
    .title = "Mega Man X5",
};

static AppResult run(const AppRun *r) {
#ifdef MMX5_HAS_GEN
  s_game.gen_code = &mmx5_gen_code;
#endif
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
};

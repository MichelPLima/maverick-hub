/*
 * Mega Man X4 no hub. O console, o laço e a apresentação são de
 * backends/psx; aqui ficam o menu do jogo e o que depende dos endereços dele
 * (docs/context/mmx4-motor.md).
 */
#include "mmx4_game.h"

#include "app/psx_game.h"
#include "mmx4_rom_toml.h"

#ifdef MMX4_HAS_GEN
void mmx4_gen_register(PsxBlockFn *t);
extern const char mmx4_gen_exe_sha256[];
#endif

static PsxGame s_game = {
    .id = "mmx4",
    .title = "Mega Man X4",
};

static AppResult run(const AppRun *r) {
#ifdef MMX4_HAS_GEN
  s_game.gen_register = mmx4_gen_register;
  s_game.gen_exe_sha256 = mmx4_gen_exe_sha256;
#endif
  return psx_app_run(&s_game, r);
}

const SnesGame g_mmx4_game = {
    .id = "mmx4",
    .title = "Mega Man X4",
    .rom_toml = k_mmx4_rom_toml,
    .run = run,
};

/*
 * Mega Man X2: o módulo do jogo para o programa do hub
 * (backends/snes/app/snes_game.h). O chip Cx4 do cartucho fica em
 * backends/snes/cx4.
 */
#include "mmx2_game.h"

/* Texto do games/mmx2/config/rom.toml, embutido pelo CMake (k_mmx2_rom_toml). */
#include "mmx2_rom_toml.h"

#ifdef MMX2_HAS_GEN
SNES_GEN_DECLARE(mmx2, k_gen);
#endif

const SnesGame g_mmx2_game = {
    .id = "mmx2",
    .title = "Mega Man X2",
    .rom_toml = k_mmx2_rom_toml,
#ifdef MMX2_HAS_GEN
    .gen = &k_gen,
#endif
};

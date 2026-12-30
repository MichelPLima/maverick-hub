/* O programa do hub: a lista dos jogos que rodam nele. */
#include <SDL.h> /* SDL_main no Windows e no Android */

#include "app/snes_game.h"
#include "mmx1_game.h"
#include "mmx2_game.h"
#include "mmx3_game.h"
#include "mmx4_game.h"
#include "mmx5_game.h"
#include "mmx6_game.h"

int main(int argc, char **argv) {
  static const SnesGame *const games[] = {&g_mmx1_game, &g_mmx2_game, &g_mmx3_game, &g_mmx4_game,
                                        &g_mmx5_game, &g_mmx6_game};
  return snes_app_main(argc, argv, games, (int)(sizeof(games) / sizeof(games[0])));
}

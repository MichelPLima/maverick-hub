/*
 * Vibração do controle no X4 e no X5: dano no jogador (ou no que ele pilota),
 * tiro carregado, Giga Attack e explosões. Só lê a RAM depois de cada quadro e
 * chama hub_input_rumble, como games/common/mmx_rumble nos jogos do SNES.
 *
 * Opção input.rumble (padrão off), comum aos jogos. MMX_RUMBLE_TRACE=1 mostra
 * cada pulso no log (testes).
 */
#ifndef XPS_RUMBLE_H
#define XPS_RUMBLE_H

#include <stdbool.h>

#include "psx.h"

typedef enum XpsRumbleShot {
  XPS_SHOT_PLAIN, /* não vibra */
  XPS_SHOT_HALF,
  XPS_SHOT_FULL,
  XPS_SHOT_WEAPON, /* arma especial carregada */
  XPS_SHOT_GIGA,
} XpsRumbleShot;

typedef struct XpsRumbleGame {
  uint32_t engine;
  uint8_t playing;                          /* estado do engine_obj com a fase em andamento */
  uint32_t player;                          /* vida em +0x5C */
  int (*ride_hp)(const Psx *p);             /* vida do que ele pilota; -1: nada */
  uint32_t weapons, weapon_count, weapon_size; /* tiros e golpes do jogador */
  uint32_t visuals, visual_count, visual_size;
  uint8_t blast;                            /* tipo da explosão de inimigos, chefes e cenário */
  XpsRumbleShot (*shot)(int type);
  bool (*giga)(const Psx *p);               /* fazendo a Giga Attack; NULL: ela é um tiro */
} XpsRumbleGame;

void xps_rumble_game(const XpsRumbleGame *game);
void xps_rumble_set_enabled(bool on);
void xps_rumble_reset(void);
void xps_rumble_after_frame(const Psx *p);

#endif

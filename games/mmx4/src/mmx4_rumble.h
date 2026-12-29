/*
 * Vibração do controle no X4: dano no jogador (ou no que ele pilota), tiro
 * carregado, Giga Attack e explosões. Só lê a RAM depois de cada quadro e
 * chama hub_input_rumble, como games/common/mmx_rumble nos jogos do SNES.
 *
 * Opção input.rumble (padrão off), comum aos jogos. MMX_RUMBLE_TRACE=1 mostra
 * cada pulso no log (testes).
 */
#ifndef MMX4_RUMBLE_H
#define MMX4_RUMBLE_H

#include <stdbool.h>

#include "psx.h"

void mmx4_rumble_set_enabled(bool on);
void mmx4_rumble_reset(void);
void mmx4_rumble_after_frame(const Psx *p);

#endif

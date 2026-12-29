/* A roda de armas do X4 na tela: vagas, ícones do HUD do jogo (lidos da VRAM
 * na hora) e o analógico. A troca é de mmx4_wheel.h. */
#ifndef MMX4_WHEEL_VIEW_H
#define MMX4_WHEEL_VIEW_H

#include "psx.h"

void mmx4_wheel_set_enabled(bool on); /* opção mmx4.weapon_wheel */
bool mmx4_wheel_enabled(void);
/* Antes de cada quadro: o analógico direito (-1 a 1, y para baixo). */
void mmx4_wheel_update(const Psx *p, float x, float y);
/* Teclas 0 a 9 e T: a vaga, sem abrir a roda. */
void mmx4_wheel_select(const Psx *p, int slot);
void mmx4_wheel_draw(const Psx *p);

#endif

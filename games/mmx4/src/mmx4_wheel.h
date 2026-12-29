/*
 * Roda de armas do X4: troca de arma e tanques sem pausar. A roda em si é de
 * core/ui/wheel.h; o desenho com os ícones do jogo, de mmx4_wheel_view.c.
 *
 * A troca é a do próprio jogo: na rotina que lê o L1 e o R1, o pedido entra
 * como "próxima arma" com só a arma pedida disponível. Som, cores e carga
 * desfeita continuam por conta dele, e quando ele não deixa trocar o pedido
 * espera um pouco e some. Os tanques repetem o que a tela de pausa faz.
 */
#ifndef MMX4_WHEEL_H
#define MMX4_WHEEL_H

#include "psx.h"

enum {
  MMX4_WHEEL_BUSTER = 0, /* 1 a 8: as armas, na ordem dos chefes */
  MMX4_WHEEL_TANK = 100, /* enche a vida */
  MMX4_WHEEL_WTANK,      /* enche as armas */
};

void mmx4_wheel_install(PsxBlockFn *table);
void mmx4_wheel_reset(void); /* esquece os pedidos (estado carregado, jogo recomeçado) */

/* Jogando, com o personagem no controle. */
bool mmx4_wheel_ready(const Psx *p);
bool mmx4_wheel_owned(const Psx *p, int slot);
/* Adianta escolher: tem energia, ou falta o que encher. */
bool mmx4_wheel_useful(const Psx *p, int slot);
float mmx4_wheel_energy(const Psx *p, int slot); /* 0 a 1 */
void mmx4_wheel_request(const Psx *p, int slot);

#endif

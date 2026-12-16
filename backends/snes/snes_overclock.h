/*
 * Overclock da CPU emulada (melhoria, desligada por padrão).
 *
 * No SNES, a lentidão vem de quadros em que a lógica do jogo não termina
 * antes do NMI: o jogo pula a vez e tudo anda mais devagar. Com fator F > 1,
 * cada acesso da CPU à memória custa 1/F dos ciclos de verdade: a CPU faz F
 * vezes mais trabalho por quadro, e a PPU, o som, o DMA e as interrupções
 * continuam no tempo do console (as interrupções chegam na mesma linha).
 *
 * O laço de espera do jogo (a CPU girando até o NMI) pode ser marcado com
 * snes_overclock_set_idle: ali o tempo anda no ritmo normal, para o
 * overclock não multiplicar à toa as instruções emuladas.
 *
 * Só vale para código que roda na CPU emulada (o original no modo timed e o
 * interpretado); o recompilado conta os ciclos por conta própria. O estado do
 * jogo muda (mais trabalho por quadro): os trajetos gravados e o comparador
 * por quadro rodam sem overclock.
 */
#ifndef MMX_BACKENDS_SNES_OVERCLOCK_H
#define MMX_BACKENDS_SNES_OVERCLOCK_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* factor <= 1 desliga. Vale a partir do próximo acesso. */
void snes_overclock_set(int factor);
int snes_overclock_get(void);

/* Faixa de PC (BBAAAA, de first a last inclusive) do laço de espera do jogo.
 * first > last desmarca. */
void snes_overclock_set_idle(uint32_t first, uint32_t last);

#ifdef __cplusplus
}
#endif

#endif

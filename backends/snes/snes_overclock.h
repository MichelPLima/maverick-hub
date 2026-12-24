/*
 * Overclock da CPU emulada (a melhoria "sem lentidão").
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

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* factor <= 1 desliga. Vale a partir do próximo acesso. */
void snes_overclock_set(int factor);
int snes_overclock_get(void);

/* Suspende o overclock do jogo inteiro (o do trecho acelerado continua). É para
 * a demonstração da tela de título: os comandos dela foram gravados no tempo do
 * console e saem do passo com a CPU mais rápida (no X2, o X morria no fim). */
void snes_overclock_hold(bool hold);

/* Trecho acelerado: enquanto factor > 1, vale o maior entre ele e o da opção.
 * É para o trabalho que uma melhoria põe a mais na CPU emulada (as linhas e
 * colunas de tiles das margens do widescreen), que no console não existe e
 * não pode tirar tempo da lógica do jogo. 1 encerra. */
void snes_overclock_section(int factor);

/* Faixa de PC (BBAAAA, de first a last inclusive) do laço de espera do jogo.
 * first > last desmarca. */
void snes_overclock_set_idle(uint32_t first, uint32_t last);

#ifdef __cplusplus
}
#endif

#endif

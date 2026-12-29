/*
 * Estados de um console em sequência, para o rebobinar: só o mais novo fica
 * inteiro; os outros viram a diferença para o seguinte (XOR, com os trechos
 * iguais pulados), numa área fixa de memória. Ao encher, os mais velhos saem.
 */
#ifndef MMX_CORE_UTIL_STATE_RING_H
#define MMX_CORE_UTIL_STATE_RING_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct StateRing StateRing;

/* state_max: o maior estado; arena: bytes para as diferenças. NULL sem
 * memória. */
StateRing *state_ring_create(size_t state_max, size_t arena);
void state_ring_free(StateRing *r);
void state_ring_clear(StateRing *r);

/* Guardar: escreva o estado (até state_max bytes) em state_ring_next e
 * confirme com o tamanho. tag volta com ele. */
uint8_t *state_ring_next(StateRing *r);
void state_ring_commit(StateRing *r, size_t size, uint8_t tag);

/* O estado mais novo, ou NULL se não há nenhum. */
const uint8_t *state_ring_top(const StateRing *r, size_t *size, uint8_t *tag);
/* Tira o mais novo; no mais velho, fica nele. */
void state_ring_drop(StateRing *r);

int state_ring_count(const StateRing *r);
size_t state_ring_bytes(const StateRing *r); /* das diferenças */

#ifdef __cplusplus
}
#endif

#endif

/*
 * Comparador por quadro do X2 e do X3 (backends/snes/frame_compare): o que não
 * importa no fim de um quadro. O escalonador é o mesmo nos dois, com as
 * variáveis nos mesmos endereços. Detalhes em docs/context/mmx2-motor.md.
 */
#ifndef MMX_CX4_COMPARE_H
#define MMX_CX4_COMPARE_H

#include <stdbool.h>
#include <stdint.h>

void mmx_cx4_compare_mask(const uint8_t *rom, const uint8_t *rec, const uint8_t *before, uint8_t *ignore);
/* A lógica do quadro terminou? */
bool mmx_cx4_frame_done(const uint8_t *wram);
/* Quantos quadros tiveram diferenças de temporização ignoradas. */
void mmx_cx4_compare_report(void);

#endif

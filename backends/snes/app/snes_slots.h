/*
 * Lugares de save state de um jogo de SNES, na pasta de dados.
 *
 * O lugar 1 usa o nome de sempre (<id>-estado.sav); os outros,
 * <id>-estado-2.sav a -6.sav. Ao lado, com a mesma raiz:
 *   .msu  um byte com o estado do MSU-1 (msu_spc_stale), fora da máquina;
 *   .img  "MHT2", data (int64), lugar do jogo (48 bytes), largura e altura
 *         (uint16) e a miniatura em RGBA. Falta nos arquivos antigos.
 */
#ifndef MMX_BACKENDS_SNES_SLOTS_H
#define MMX_BACKENDS_SNES_SLOTS_H

#include <stdbool.h>
#include <stdint.h>

#include "ui/slots.h"

#ifdef __cplusplus
extern "C" {
#endif

/* dir termina em barra; vazia desliga. */
void snes_slots_init(const char *dir, const char *id);
bool snes_slots_used(int slot);
/* place: onde o jogo está (texto da tela). */
bool snes_slots_save(int slot, bool msu_stale, const char *place);
bool snes_slots_load(int slot, bool *msu_stale);
/* Preenche a tela (as miniaturas vão para imagens do vídeo). */
void snes_slots_view(Slots *s);

#ifdef __cplusplus
}
#endif

#endif

/*
 * Tela "Botões": mostra e troca o que cada botão do console (e o rebobinar)
 * usa no teclado e no controle. Desenhada por cima do hub ou do jogo parado.
 *
 * Confirmar num quadro espera o próximo aperto (até seis segundos; Esc
 * cancela). Se ele já era de outro botão, os dois trocam. As opções gravadas
 * são as input.kb.* e input.pad.* de input.h.
 */
#ifndef MMX_CORE_REMAP_H
#define MMX_CORE_REMAP_H

#include <stdbool.h>
#include <stdint.h>

#include "input/input.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Remap {
  int row;      /* uma por botão do console; a última é "restaurar" */
  bool pad;     /* coluna do controle */
  bool waiting; /* esperando o aperto */
  uint32_t until;
} Remap;

/* Grava uma opção; quem chama também relê os mapeamentos
 * (hub_input_load_bindings) antes de voltar. */
typedef void (*RemapSet)(const char *key, const char *value, void *user);

/* Botões e nomes do PlayStation (true) ou do SNES (padrão). */
void remap_set_psx(bool psx);

void remap_open(Remap *r);
/* Uma vez por quadro: desiste da espera que venceu. */
void remap_tick(Remap *r);
/* Devolve true para fechar a tela. */
bool remap_handle(Remap *r, InputAction a, RemapSet set, void *user);
bool remap_pointer(Remap *r, float px, float py, int fb_w, int fb_h, RemapSet set, void *user);
void remap_draw(const Remap *r, int fb_w, int fb_h);

#ifdef __cplusplus
}
#endif

#endif

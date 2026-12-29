/*
 * Arquivos dos lugares de save state de um jogo, na pasta de dados:
 * <id>-estado.sav (o primeiro) e <id>-estado-N.sav, com um .img ao lado
 * (miniatura, onde o jogo estava e a data). O conteúdo do .sav é do console.
 */
#ifndef MMX_CORE_APP_STATE_SLOTS_H
#define MMX_CORE_APP_STATE_SLOTS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "ui/slots.h"

#ifdef __cplusplus
extern "C" {
#endif

/* dir termina em separador; vazia, os lugares ficam desligados. */
void state_slots_init(const char *dir, const char *id);
bool state_slots_path(char *out, size_t n, int slot, const char *ext);
bool state_slots_used(int slot);

/* Grava o estado e a miniatura: o meio da imagem (crop_w x crop_h, sem as
 * margens do widescreen) pela metade. img e place podem ser NULL. */
bool state_slots_write(int slot, const void *state, size_t size, const uint32_t *img, int w, int h, int crop_w,
                       int crop_h, const char *place);
/* O estado do lugar (liberar com free), ou NULL. */
uint8_t *state_slots_read(int slot, size_t *size, size_t max);

/* Preenche a tela dos lugares (core/ui/slots). */
void state_slots_view(Slots *s);

#ifdef __cplusplus
}
#endif

#endif

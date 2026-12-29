/*
 * Imagem de disco: um .bin com setores crus de 2352 bytes, direto ou por um
 * .cue de uma faixa (lista simples de um arquivo só).
 */
#ifndef MMX_BACKENDS_PSX_DISC_H
#define MMX_BACKENDS_PSX_DISC_H

#include <stdbool.h>
#include <stdint.h>

#include "mods/patch.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PsxDisc PsxDisc;

PsxDisc *psx_disc_open(const char *path);
void psx_disc_close(PsxDisc *d);
/* Tradução ou hack em PPF: vale para tudo que for lido daqui em diante, sem
 * mexer na imagem. Recusa o que não é PPF ou foi feito para outra imagem. */
PatchStatus psx_disc_patch(PsxDisc *d, const char *path);
uint32_t psx_disc_sectors(const PsxDisc *d);
/* No formato de PsxHost.read_sector (user é o PsxDisc). */
bool psx_disc_read(void *user, uint32_t lba, uint8_t *out);

#ifdef __cplusplus
}
#endif

#endif

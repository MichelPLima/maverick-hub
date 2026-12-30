/*
 * Imagem de disco: um .bin com setores crus de 2352 bytes, direto ou por um
 * .cue de uma faixa (lista simples de um arquivo só).
 */
#ifndef MMX_BACKENDS_PSX_DISC_H
#define MMX_BACKENDS_PSX_DISC_H

#include <stdbool.h>
#include <stdint.h>

#include "mods/patch.h"
#include "psx_delta.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PsxDisc PsxDisc;

PsxDisc *psx_disc_open(const char *path);
void psx_disc_close(PsxDisc *d);
/* Tradução, hack ou mod em PPF ou xdelta: vale para tudo que for lido daqui em
 * diante, sem mexer na imagem. Recusa outros formatos e o que foi feito para
 * outra imagem. Um xdelta é aplicado uma vez só, no arquivo cache (dezenas de
 * MB, segundos), que serve às partidas seguintes e é refeito se o patch muda;
 * progress (pode ser NULL) acompanha. */
PatchStatus psx_disc_patch(PsxDisc *d, const char *path, const char *cache, PatchProgress progress, void *user);
uint32_t psx_disc_sectors(const PsxDisc *d);
/* No formato de PsxHost.read_sector (user é o PsxDisc). */
bool psx_disc_read(void *user, uint32_t lba, uint8_t *out);

#ifdef __cplusplus
}
#endif

#endif

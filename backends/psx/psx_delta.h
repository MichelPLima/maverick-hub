/*
 * Disco de um mod que chega como xdelta: refaz o disco inteiro, às vezes maior
 * que o original. Aplicar custa segundos e o resultado passa de 700 MB, então
 * ele é feito uma vez e guardado como um arquivo menor: para cada setor, de
 * qual setor do original ele veio ou, se é novo, o conteúdo.
 *
 * Serve porque a maioria dos setores só muda de lugar: o cabeçalho sai da
 * posição e, nos de filme e música, o EDC pode ser refeito.
 */
#ifndef MMX_BACKENDS_PSX_DELTA_H
#define MMX_BACKENDS_PSX_DELTA_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "mods/patch.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PSX_SECTOR 2352

typedef struct PsxDelta PsxDelta;

/* Faz o arquivo out com o patch aplicado na imagem original. */
PatchStatus psx_delta_build(const char *source, const char *patch_path, const char *out,
                            PatchProgress progress, void *user);

/* Abre um arquivo já feito. NULL: não existe, está incompleto, ou é de outro
 * patch ou de outra imagem. */
PsxDelta *psx_delta_open(const char *path, uint32_t source_sectors, const char *patch_path);
void psx_delta_close(PsxDelta *d);
uint32_t psx_delta_sectors(const PsxDelta *d);
/* Lê até n setores a partir de lba. Devolve quantos vieram. */
uint32_t psx_delta_read(PsxDelta *d, FILE *source, uint32_t lba, uint32_t n, uint8_t *out);

#ifdef __cplusplus
}
#endif

#endif

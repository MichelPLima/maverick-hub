/*
 * PPF (PlayStation Patch File, versões 1, 2 e 3): traduções e hacks de imagens
 * de disco. A imagem não é regravada: o patch fica na memória e corrige cada
 * pedaço que é lido dela.
 */
#ifndef MMX_CORE_MODS_PPF_H
#define MMX_CORE_MODS_PPF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PPF_BLOCK 1024

typedef struct PpfPatch PpfPatch;

/* data continua sendo de quem chamou e tem que viver tanto quanto o patch.
 * NULL: não é PPF, ou está corrompido. */
PpfPatch *ppf_open(const uint8_t *data, size_t size);
void ppf_free(PpfPatch *p);

/* Alguns trazem um pedaço da imagem original, para conferir: PPF_BLOCK bytes a
 * partir de *offset. NULL: este não traz. */
const uint8_t *ppf_original(const PpfPatch *p, uint64_t *offset);

/* Onde termina o último pedaço corrigido. */
uint64_t ppf_end(const PpfPatch *p);

/* Corrige n bytes lidos da posição offset da imagem. */
void ppf_apply(const PpfPatch *p, uint64_t offset, uint8_t *buf, size_t n);

#ifdef __cplusplus
}
#endif

#endif

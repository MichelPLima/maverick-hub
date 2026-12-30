/*
 * Descompressor de LZMA2, o suficiente para as seções de um xdelta: uma
 * corrente .xz que chega em pedaços, cada um com blocos inteiros.
 */
#ifndef MMX_CORE_MODS_LZMA2_H
#define MMX_CORE_MODS_LZMA2_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Lzma2 Lzma2;

/* Lê o começo de um .xz (cabeçalho da corrente e do primeiro bloco). *used
 * recebe quantos bytes ele ocupa. NULL: não é .xz, ou usa outro filtro. */
Lzma2 *lzma2_open_xz(const uint8_t *in, size_t n, size_t *used);
/* Sem o .xz em volta: só o byte que diz o tamanho do dicionário. */
Lzma2 *lzma2_open(uint8_t dict_prop);
void lzma2_free(Lzma2 *z);

/* Descomprime um pedaço, que tem que dar exatamente out_n bytes. O resultado
 * vale até a próxima chamada. NULL: corrompido ou sem memória. */
const uint8_t *lzma2_piece(Lzma2 *z, const uint8_t *in, size_t n, size_t out_n);

#ifdef __cplusplus
}
#endif

#endif

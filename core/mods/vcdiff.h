/*
 * xdelta (VCDIFF, RFC 3284): o formato dos mods que trocam um disco inteiro.
 * O resultado sai em janelas, na ordem, sem precisar caber na memória.
 *
 * Aceita o que o xdelta3 grava: um segmento da origem por janela e seções sem
 * compressão ou em LZMA.
 */
#ifndef MMX_CORE_MODS_VCDIFF_H
#define MMX_CORE_MODS_VCDIFF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "mods/patch.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct VcdiffIo {
  void *user;
  /* Lê n bytes da origem. false: não há tantos, ou não deu para ler. */
  bool (*read)(void *user, uint64_t at, uint8_t *buf, size_t n);
  /* Pode ser NULL. n bytes do resultado, a partir de to, vieram de from na
   * origem. Chega antes da janela em que estão. */
  void (*copied)(void *user, uint64_t to, uint64_t from, size_t n);
  /* Mais uma janela pronta e conferida. false: parar (PATCH_NO_MEMORY). */
  bool (*window)(void *user, uint64_t at, const uint8_t *data, size_t n);
} VcdiffIo;

bool vcdiff_detect(const uint8_t *data, size_t size);
/* PATCH_WRONG_SOURCE: a soma de uma janela não bate, ou a origem é curta. */
PatchStatus vcdiff_apply(const uint8_t *patch, size_t size, const VcdiffIo *io);

#ifdef __cplusplus
}
#endif

#endif

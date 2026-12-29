/*
 * De onde veio o código gerado (tools/recompiler/psx_recomp.py): cada rotina
 * com os trechos do executável que ela traduz. Com um patch no disco, as que
 * ele mudou saem da tabela e rodam no interpretador; o resto continua nativo.
 */
#ifndef MMX_BACKENDS_PSX_GEN_H
#define MMX_BACKENDS_PSX_GEN_H

#include "psx.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PsxGenRange {
  uint32_t start, crc; /* CRC-32 das palavras */
  uint16_t words;
  uint8_t more; /* a rotina continua no próximo trecho */
} PsxGenRange;

typedef struct PsxGenCode {
  const PsxGenRange *ranges;
  int count;
} PsxGenCode;

/* Compara com o executável recém-carregado na RAM e tira da tabela (também os
 * ganchos) as rotinas diferentes. Devolve quantas. */
int psx_gen_check(const Psx *p, const PsxGenCode *code, PsxBlockFn *table);

#ifdef __cplusplus
}
#endif

#endif

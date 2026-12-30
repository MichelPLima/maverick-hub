/*
 * O código gerado de um jogo (tools/recompiler/psx_recomp.py) e quando ele vale.
 *
 * O mesmo endereço pode ter código diferente: overlays que o jogo troca com a
 * partida andando, e discos modificados. Cada rotina gerada leva o CRC-32 dos
 * trechos que traduz, e um endereço pode ter várias. Na primeira vez que ele
 * roda, a que bate com a RAM fica valendo; se nenhuma bate, o interpretador
 * assume, com o mesmo resultado. A escolha é desfeita quando o CD escreve por
 * cima, quando o jogo limpa o cache de instruções e quando um estado é
 * carregado.
 */
#ifndef MMX_BACKENDS_PSX_GEN_H
#define MMX_BACKENDS_PSX_GEN_H

#include "psx.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Mudou o que o recompilador escreve: mude aqui e lá. */
#define PSX_GEN_FORMAT 2

typedef struct PsxGenRange {
  uint32_t start, crc; /* CRC-32 das palavras */
  uint32_t words;
} PsxGenRange;

typedef struct PsxGenFn {
  PsxBlockFn fn;
  uint32_t range, block; /* os primeiros, nas listas de PsxGenCode */
  uint16_t ranges, blocks;
} PsxGenFn;

typedef struct PsxGenCode {
  const PsxGenRange *ranges;
  const uint32_t *blocks; /* por onde se entra na rotina */
  const PsxGenFn *fns;
  int fn_count;
} PsxGenCode;

/* Liga o código a um console, com uma tabela nova (host.native). code pode ser
 * NULL: tudo no interpretador. Os ganchos vêm depois, na mesma tabela; o que
 * eles acham no lugar continua certo mesmo que o código mude. Um console por
 * vez. false: sem memória. */
bool psx_gen_attach(Psx *p, const PsxGenCode *code);
PsxBlockFn *psx_gen_table(void);
void psx_gen_detach(Psx *p);
/* Tira os ganchos em rotinas que não são nenhuma das conhecidas: num disco
 * modificado, elas podem fazer outra coisa. Com o executável já na RAM. Devolve
 * quantos saíram. */
int psx_gen_drop_hooks(Psx *p);
/* A RAM vai ser trocada por outra (save state, rebobinar). Chamar antes. */
void psx_gen_before_restore(Psx *p, const uint8_t *ram);
/* A RAM inteira foi trocada (o console foi religado). */
void psx_gen_reset(Psx *p);

/* Testes: rotinas em uso cujo código na RAM já não é o delas. */
int psx_gen_stale(const Psx *p, uint32_t *first);

#ifdef __cplusplus
}
#endif

#endif

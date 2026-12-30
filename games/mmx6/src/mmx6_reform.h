/*
 * Modo Reforma do X6: as fases, o Nightmare e os chefes refeitos. Cada parte
 * tem a sua opção (mmx6.reform.*) e só vale com o modo ligado (mmx6.mode).
 *
 * As mudanças de uma fase são tabelas (mmx6_stages.c): objetos trocados ou
 * tirados, blocos copiados de outro ponto da mesma fase e palavras da memória.
 * São aplicadas quando a fase acaba de carregar, e só se o que está na memória
 * for o do disco original: com um mod que já mudou aquilo, nada acontece. O
 * jogo relê tudo do disco na carga seguinte, então desligar não deixa resto.
 *
 * O motivo de cada mudança está em docs/context/mmx6-problemas.md; os
 * endereços, em docs/context/mmx6-motor.md.
 */
#ifndef MMX6_REFORM_H
#define MMX6_REFORM_H

#include "psx.h"

typedef enum Mmx6Reform {
  MMX6_REFORM_MAGMA, /* mmx6_magma.h */
  MMX6_REFORM_AMAZON,
  MMX6_REFORM_NORTH,
  MMX6_REFORM_RECYCLE,
  MMX6_REFORM_MUSEUM,
  MMX6_REFORM_INAMI,
  MMX6_REFORM_LASER,
  MMX6_REFORM_LABS,
  /* daqui em diante, em todas as fases */
  MMX6_REFORM_RESCUE,    /* mmx6_rescue.h */
  MMX6_REFORM_NIGHTMARE, /* mmx6_nightmare.h */
  MMX6_REFORM_BOSSES,
  MMX6_REFORM_RANKS,
  MMX6_REFORM_COUNT
} Mmx6Reform;

/* Nome de cada parte na opção mmx6.reform.<nome>. */
extern const char *const mmx6_reform_names[MMX6_REFORM_COUNT + 1];

void mmx6_reform_set(uint32_t mask); /* bit 1 << Mmx6Reform; 0: o jogo original */
/* "all" ou nomes separados por vírgula. false: nome desconhecido. */
bool mmx6_reform_parse(const char *text, uint32_t *mask);
void mmx6_reform_install(PsxBlockFn *table);

/* --- tabelas de uma fase --------------------------------------------------------- */

/* Um registro da lista de objetos: tipo, subtipo e espécie (mmx6_ram.h). */
typedef struct Mmx6Record {
  uint8_t type, sub, kind;
  uint16_t x, y;
} Mmx6Record;

typedef struct Mmx6RecordEdit {
  uint16_t index; /* na lista do trecho ou, com MMX6_FIXED, na dos que existem desde o começo */
  Mmx6Record was, now;
} Mmx6RecordEdit;
#define MMX6_FIXED 0x8000u
/* Um registro aqui nunca nasce: a câmera não chega lá. */
#define MMX6_NOWHERE 0x7F00u

/* Retângulo de blocos de 16 pixels, na fase inteira, copiado de outro ponto
 * dela, de cima para baixo e na ordem da tabela. As telas de destino não podem
 * se repetir na grade. */
typedef struct Mmx6BlockCopy {
  uint16_t to_x, to_y, w, h, from_x, from_y;
} Mmx6BlockCopy;

typedef struct Mmx6WordEdit {
  uint32_t at, was, now;
} Mmx6WordEdit;

typedef struct Mmx6StageEdit {
  uint8_t part, stage, area;
  uint8_t layer;        /* dos blocos; 0: onde se pisa */
  uint32_t blocks_hash; /* dos blocos de destino e de origem, no original */
  const Mmx6RecordEdit *records;
  const Mmx6BlockCopy *blocks;
  const Mmx6WordEdit *words;
  uint16_t record_count, block_count, word_count;
} Mmx6StageEdit;

extern const Mmx6StageEdit mmx6_stage_edits[]; /* mmx6_stages.c */
extern const int mmx6_stage_edit_count;

/* Um número de 16 bits do executável, de uma tabela ou de uma instrução. Ele não é relido do disco: o que a
 * reforma troca, ela devolve quando a parte está desligada. */
typedef struct Mmx6NumberEdit {
  uint8_t part;
  uint32_t at;
  uint16_t was, now;
} Mmx6NumberEdit;

extern const Mmx6NumberEdit mmx6_number_edits[]; /* mmx6_numbers.c */
extern const int mmx6_number_edit_count;

#endif

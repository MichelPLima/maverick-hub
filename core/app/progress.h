/*
 * Arquivo do salvamento automático de um jogo: o progresso, um byte por linha
 * ("nome=XX"), com o jogo na primeira. Quais bytes são e o que fazer com eles
 * é com o jogo.
 */
#ifndef MMX_CORE_APP_PROGRESS_H
#define MMX_CORE_APP_PROGRESS_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PROGRESS_MAX_FIELDS 352

typedef struct ProgressFile {
  const char *id; /* vai na primeira linha do arquivo */
  int count;
  const char *const *names; /* na ordem do arquivo */
  /* Bits que só aparecem, nunca somem: um progresso que não tem todos os do
   * arquivo guarda o arquivo antigo como .bak. 0: o campo pode mudar. */
  const uint8_t *keeps;
} ProgressFile;

/* Lê o arquivo. false: não há um válido. */
bool progress_read(const ProgressFile *f, const char *path, uint8_t *v);
/* Grava o progresso (ao lado, com troca no fim). */
bool progress_write(const ProgressFile *f, const char *path, const uint8_t *v);

#ifdef __cplusplus
}
#endif

#endif

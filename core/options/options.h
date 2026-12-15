/*
 * Opções do hub: arquivo de texto com uma "chave = valor" por linha.
 *
 * Linhas vazias e as que começam com '#' ou ';' são ignoradas. As chaves
 * usam pontos para agrupar ("video.filter"). Uma chave ausente vale o padrão
 * passado a quem lê, e o padrão de toda melhoria é desligado: um arquivo
 * vazio é o jogo original.
 *
 * O arquivo é regravado inteiro em options_save, em ordem alfabética.
 * Comentários do arquivo original não são preservados.
 */
#ifndef MMX_CORE_OPTIONS_H
#define MMX_CORE_OPTIONS_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Options Options;

Options *options_create(void);
void options_free(Options *o);

/* Lê o arquivo e acrescenta (ou sobrescreve) as chaves. Arquivo ausente não é
 * erro: devolve true e não muda nada. */
bool options_load(Options *o, const char *path);
bool options_save(const Options *o, const char *path);

/* Interpreta um texto "chave=valor" (por exemplo, de --set na linha de comando). */
bool options_parse_assignment(Options *o, const char *text);

const char *options_get(const Options *o, const char *key, const char *def);
int options_get_int(const Options *o, const char *key, int def);
bool options_get_bool(const Options *o, const char *key, bool def);
/* Índice do valor em choices (terminada em NULL), ou def se ausente/inválido. */
int options_get_choice(const Options *o, const char *key, const char *const *choices, int def);

void options_set(Options *o, const char *key, const char *value);
void options_set_int(Options *o, const char *key, int value);
void options_set_bool(Options *o, const char *key, bool value);

#ifdef __cplusplus
}
#endif

#endif

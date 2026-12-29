/*
 * Controle por script para execuções reproduzíveis, comum aos consoles.
 *
 * Sintaxe: "quadro[-fim]:BOTÃO[+BOTÃO...]", separados por espaço, vírgula ou
 * quebra de linha. Sem fim, o botão fica apertado por 4 quadros. '#' começa
 * comentário até o fim da linha. Os nomes dos botões são os do console.
 */
#ifndef MMX_CORE_PAD_SCRIPT_H
#define MMX_CORE_PAD_SCRIPT_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Acrescenta os passos do texto; names tem count nomes (bit i = names[i]).
 * Devolve false se houver erro de sintaxe (a mensagem vai para o stderr). */
bool pad_script_parse(const char *text, const char *const *names, int count);
/* Lê e acrescenta os passos de um arquivo. */
bool pad_script_load(const char *path, const char *const *names, int count);
/* Quantos passos estão carregados. */
int pad_script_count(void);
/* Botões apertados no quadro. */
uint32_t pad_script_held(int frame);

#ifdef __cplusplus
}
#endif

#endif

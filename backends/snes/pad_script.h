/*
 * Controle por script para execuções reproduzíveis (porta 1), sem o limite
 * de 256 passos do SNESRECOMP_PAD_SCRIPT do snesrecomp.
 *
 * A sintaxe é a mesma do snesrecomp: "quadro[-fim]:BOTÃO[+BOTÃO...]",
 * separados por espaço, vírgula ou quebra de linha. Sem fim, o botão fica
 * apertado por 4 quadros. '#' começa comentário até o fim da linha. Botões:
 * B Y SELECT START UP DOWN LEFT RIGHT A X L R.
 *
 * Os quadros contam as chamadas de snes_pad_script_apply, que o laço principal
 * faz uma vez por quadro, logo depois de snesrecomp_realframe_begin. É a mesma
 * contagem do SNESRECOMP_PAD_SCRIPT, então os scripts antigos valem como estão.
 * Com um script carregado, ele é a única entrada da porta 1.
 */
#ifndef MMX_BACKENDS_SNES_PAD_SCRIPT_H
#define MMX_BACKENDS_SNES_PAD_SCRIPT_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Acrescenta os passos do texto. Devolve false se houver erro de sintaxe
 * (a mensagem vai para o stderr). */
bool snes_pad_script_parse(const char *text);

/* Lê e acrescenta os passos de um arquivo. */
bool snes_pad_script_load(const char *path);

/* Quantos passos estão carregados. */
int snes_pad_script_count(void);

/* Define o último quadro já jogado (ex.: o quadro de um save state carregado):
 * o próximo snes_pad_script_apply aplica o quadro n + 1. */
void snes_pad_script_set_frame(int n);

/* Avança um quadro e aplica os botões à porta 1. Não faz nada sem script. */
void snes_pad_script_apply(void);

#ifdef __cplusplus
}
#endif

#endif

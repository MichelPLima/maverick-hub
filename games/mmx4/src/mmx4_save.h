/*
 * Salvamento automático do X4: grava o progresso quando ele muda no meio do
 * jogo (item pego, chefe vencido), sem esperar a tela do memory card. O jogo
 * do X e o do Zero são separados: um arquivo para cada.
 *
 * Opção mmx4.autosave (padrão off). Carregar funciona com ela desligada, se
 * houver um arquivo.
 */
#ifndef MMX4_SAVE_H
#define MMX4_SAVE_H

#include <stdbool.h>

#include "app/saved_game.h"
#include "psx.h"

/* path: o arquivo do X; o do Zero ganha "-zero" antes da extensão. */
void mmx4_save_init(const char *path);
void mmx4_save_set_auto(bool on);
void mmx4_save_reset(void); /* outro estado do jogo: esquece o quadro anterior */
bool mmx4_save_after_frame(const Psx *p); /* true: gravou agora */
/* Os salvamentos que há, para a pergunta. */
int mmx4_save_list(SavedGame *out, int max);
/* Arma o carregamento do i-ésimo; quem chama reinicia o console. */
bool mmx4_save_load(int i);

#endif

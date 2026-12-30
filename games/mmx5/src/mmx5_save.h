/*
 * Salvamento automático do X5: grava o progresso quando o jogo o guarda (o fim
 * de cada fase, antes da tela do memory card) e quando um item permanente é
 * pego. O X e o Zero dividem o mesmo jogo: um arquivo só, com o bloco que iria
 * para o memory card.
 *
 * Opção mmx5.autosave (padrão off). Carregar funciona com ela desligada, se
 * houver um arquivo.
 */
#ifndef MMX5_SAVE_H
#define MMX5_SAVE_H

#include <stdbool.h>

#include "app/saved_game.h"
#include "psx.h"

void mmx5_save_init(const char *path);
void mmx5_save_set_auto(bool on);
void mmx5_save_reset(void); /* outro estado do jogo: esquece o quadro anterior */
bool mmx5_save_after_frame(const Psx *p); /* true: gravou agora */
/* O salvamento que há, para a pergunta. */
int mmx5_save_list(SavedGame *out, int max);
/* Arma o carregamento; quem chama reinicia o console. */
bool mmx5_save_load(int id);

#endif

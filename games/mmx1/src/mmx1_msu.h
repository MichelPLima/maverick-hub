/*
 * MSU-1 do X1: troca as músicas do SPC por faixas PCM do usuário, mantendo os
 * efeitos sonoros do jogo. Detalhes do driver de som em
 * docs/context/mmx1-som.md.
 *
 * Opções:
 *   mmx1.msu1 = on|off           (padrão off)
 *   mmx1.msu1.dir = pasta        (padrão <dados do usuário>/msu1/mmx1)
 *   mmx1.msu1.prefix = nome      (padrão mmx1: arquivos mmx1-<n>.pcm)
 *   mmx1.msu1.volume = 0..100    (padrão 80)
 *   mmx1.msu1.track.<XX> = n     (música $XX do jogo -> faixa n; 0 deixa
 *                                 no SPC; padrão: n = $XX - $10, de $11 a
 *                                 $30, como nos pacotes MSU-1 do X1)
 */
#ifndef MMX1_MSU_H
#define MMX1_MSU_H

#include <stdbool.h>

#include "options/options.h"

void mmx1_msu_init(const Options *o, const char *default_dir);
/* Liga ou desliga. Vale a partir da próxima música do jogo. */
void mmx1_msu_set_enabled(bool on);
void mmx1_msu_set_volume(int percent);
/* Depois de cada quadro: segue os fades e paradas que o jogo pediu. */
void mmx1_msu_after_frame(void);

#endif

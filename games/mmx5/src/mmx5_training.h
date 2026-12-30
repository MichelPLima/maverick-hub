/* Treino de chefes do X5 (backends/psx/app/psx_training.h).
 *
 * As lutas são as da revanche, em Zero Space 4: cada sala é um ponto de
 * retorno da fase, com os gráficos dela, e a luta começa sozinha. Nas fases
 * dos chefes não dá para saltar para a porta: o cenário é carregado aos poucos
 * enquanto se anda.
 *
 * Com o equipamento completo a luta é a do fim do jogo, com o chefe no nível
 * máximo. Sem nada, é a de quem escolhe esse chefe primeiro. */
#ifndef MMX5_TRAINING_H
#define MMX5_TRAINING_H

#include "app/psx_training.h"

extern const PsxTraining g_mmx5_training;

void mmx5_training_install(PsxBlockFn *table);

#endif

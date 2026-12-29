/* Treino de chefes do X4: os oito das fases, com o X ou com o Zero. A máquina
 * é backends/psx/app/psx_training; o caminho até a fase, mmx4_start. */
#ifndef MMX4_TRAINING_H
#define MMX4_TRAINING_H

#include "app/psx_training.h"

extern const PsxTraining g_mmx4_training;
/* Os chefes na ordem das fases (1 a 8); termina em NULL. */
extern const char *const mmx4_bosses[9];

#endif

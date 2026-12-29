/*
 * Do liga até um progresso dado, sem passar pelo título: para carregar o
 * salvamento automático e para o treino de chefes.
 *
 * O caminho é o do próprio jogo. No fim de jogo ele oferece "Continue", que
 * lê o progresso de uma área da memória com o formato do memory card e segue
 * para a base. Aqui, com o console recém-ligado, o filme da abertura é pulado,
 * o progresso é escrito nessa área e o jogo é posto nesse passo. Para uma
 * fase, a troca acontece assim que a base começaria.
 */
#ifndef MMX4_START_H
#define MMX4_START_H

#include <stdbool.h>
#include <stdint.h>

#include "psx.h"

/* O progresso, como no memory card. */
typedef struct Mmx4Progress {
  uint8_t character; /* 0: X, 1: Zero */
  uint8_t max_hp;    /* 0x20, mais 2 por coração */
  uint8_t arm;       /* buster da armadura: 0 nenhum, 1 stock, 2 plasma */
  uint8_t armor;     /* peças, bits 0 a 3 */
  uint8_t bosses;    /* vencidos (as armas), bits 0 a 7 */
  uint8_t story;     /* até onde a história foi */
  uint16_t upgrades; /* corações nos bits 0 a 7; tanques nos 12 a 15 */
  uint16_t keys[16]; /* os botões escolhidos no menu do jogo */
  uint8_t secret_armor;
} Mmx4Progress;

/* O progresso de agora, na RAM do jogo. */
void mmx4_progress_read(const Psx *p, Mmx4Progress *out);

/* Arma o caminho; quem chama reinicia o console em seguida. stage -1: até a
 * base. */
void mmx4_start(const Mmx4Progress *progress, int stage, int area, int checkpoint);
void mmx4_start_cancel(void);
bool mmx4_start_busy(void); /* a caminho: rodar sem mostrar */
/* Antes de cada quadro, a caminho. Devolve os botões que o jogo recebe. */
uint16_t mmx4_start_drive(Psx *p);

#endif

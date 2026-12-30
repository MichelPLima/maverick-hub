/*
 * Do liga até um progresso dado, sem passar pelo título: para carregar o
 * salvamento automático e para o treino de chefes. O mesmo que
 * games/mmx4/src/mmx4_start.h, com o caminho do X5.
 *
 * O progresso é o bloco que o jogo monta para o memory card. Ele fica numa
 * área da RAM no fim de cada fase, e o "Continue" do fim de jogo lê dali: com o
 * console recém-ligado, o filme da abertura é pulado, o bloco é escrito nessa
 * área e o jogo é posto nesse passo. Para uma fase, a troca acontece assim que
 * a escolha de fase começaria.
 */
#ifndef MMX5_START_H
#define MMX5_START_H

#include <stdbool.h>
#include <stdint.h>

#include "psx.h"

#define MMX5_BLOCK 0x154 /* sem a soma de conferência */

/* Onde fica cada coisa no bloco. O resto está em docs/context/mmx5-motor.md. */
enum {
  MMX5_B_EMPTY = 0x00,   /* 0xFF: não há progresso */
  MMX5_B_LEVEL = 0x02,   /* dificuldade do menu do jogo */
  MMX5_B_HEARTS = 0x20,  /* 32 bits: 0 a 15 vida, 16 a 31 energia de arma */
  MMX5_B_TANKS = 0x24,   /* 16 bits: 0x1000 e 0x2000 sub-tanques, 0x4000 o das armas, 0x8000 o das vidas */
  MMX5_B_KEYS = 0x26,    /* 16 x 16 bits: os botões escolhidos */
  MMX5_B_MAX_HP = 0x46,  /* X e Zero */
  MMX5_B_MAX_WEAPON = 0x48, /* X e Zero */
  MMX5_B_BOSSES = 0x4A,  /* vencidos (as armas), bits 0 a 7 */
  MMX5_B_ULTIMATE = 0x51, /* armadura final do X */
  MMX5_B_ZERO = 0x58,    /* bit 0x10: armadura negra do Zero */
  MMX5_B_CAPSULES = 0x59, /* peças das armaduras, 4 bits cada */
  MMX5_B_RANK = 0x5B,    /* patente do X e do Zero: 0 a mais alta */
  MMX5_B_TIME = 0xE0,    /* 32 bits: tempo que falta para a colisão, em quadros */
  MMX5_B_SCENES = 0x132, /* 32 bytes: cenas que faltam mostrar; 0xFF: nenhuma */
};

/* O último progresso que o jogo guardou, com os itens permanentes pegos desde
 * então. false: não há, ou não é desta partida. */
bool mmx5_progress_read(const Psx *p, uint8_t out[MMX5_BLOCK]);

/* Uma fase, a partir de um ponto de retorno. */
typedef struct Mmx5Place {
  uint8_t stage, area, checkpoint;
  uint8_t character; /* 0: X, 1: Zero */
  uint8_t armor;     /* do X: 0 nenhuma, 1 Fourth, 2 Falcon, 3 Gaea, 4 Ultimate */
} Mmx5Place;

/* Arma o caminho; quem chama reinicia o console em seguida. place NULL: até
 * onde o jogo seguiria sozinho. */
void mmx5_start(const uint8_t block[MMX5_BLOCK], const Mmx5Place *place);
void mmx5_start_cancel(void);
bool mmx5_start_busy(void); /* a caminho: rodar sem mostrar */
/* Antes de cada quadro, a caminho. Devolve os botões que o jogo recebe. */
uint16_t mmx5_start_drive(Psx *p);

#endif

/* Endereços da RAM do X6 (SLUS-01395, versão 1.1) usados pelo módulo. O que
 * cada um guarda está em docs/context/mmx6-motor.md. */
#ifndef MMX6_RAM_H
#define MMX6_RAM_H

#include "xps.h"

/* A partida (engine_obj do X4): estado do jogo e o que vai para o memory card. */
#define X6_ENGINE 0x800CCED0u
#define X6_STAGE (X6_ENGINE + XPS_STAGE)
#define X6_AREA (X6_ENGINE + XPS_AREA)
#define X6_PLAYING 0x0A /* fase em andamento, o valor de X6_ENGINE */

#define X6_PLAYER 0x800970A0u
#define X6_PLAYER_PHASE 0x06u /* parte da ação em andamento (+5) */
#define X6_PLAYER_X 0x0Au
#define X6_PLAYER_Y 0x0Eu
#define X6_PLAYER_HELD 0x7Cu /* u16: botões segurados; 8: baixo */

/* Camadas do cenário, de XPS_LAYER_SIZE bytes; a posição vertical em +0xE. */
#define X6_LAYERS 0x800971F8u

/* Cenário: [linha][coluna] de blocos de 16 pixels (u16) em cada tela de 256, a
 * partir do ponteiro X6_MAP_COPY (a cópia que cada recomeço usa) ou do
 * XPS_SP_TILE_PIXELS (a que vale agora); 4 bytes por bloco em
 * XPS_SP_TILE_ATTRS, o primeiro é a colisão. */
#define X6_MAP_COPY 0x800A21B0u
#define X6_SCREEN_SIZE 0x200u
#define X6_SCREEN_BLOCKS 16u
enum { X6_BLOCK_SOLID = 0x38, X6_BLOCK_SPIKE = 0x3F };

/* A partir de X6_ENGINE */
#define X6_GAME_POINT 0x1Du    /* ponto de retorno */
#define X6_GAME_RESUME 0x1Eu   /* 0: começo ou volta da morte; -1: passou uma porta */
#define X6_GAME_LIVES 0x39u
#define X6_GAME_ITEMS 0x6Au    /* u16; 0x8000: EX Tank */
#define X6_GAME_REPLOIDS 0xD8u /* 128 estados de 4 bits */
#define X6_REPLOID_COUNT 128u
enum { X6_REPLOID_WAITING = 0, X6_REPLOID_RESCUED = 2, X6_REPLOID_DEAD = 3, X6_REPLOID_LOST = 4 };

/* Fases que não são fases: 0x0B cenas, 0x0D a 0x0F telas. */
enum { X6_STAGE_INTRO = 0, X6_STAGE_SCENE = 0x0B, X6_STAGE_SELECT = 0x0D, X6_STAGE_REPORT = 0x0F, X6_STAGE_SECRET = 0x13 };

#endif

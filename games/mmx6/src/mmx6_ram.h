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

/* Imagem e widescreen (mmx6_engine.c) */
#define X6_DRAW_INFO 0x8009B7A0u     /* ponteiro: DISPENV, DRAWENV e a lista de ordenação em +0x70 */
#define X6_TILE_CACHE 0x800A21B8u    /* [3][32][64], u16 */
#define X6_LAYOUT_WIDTH 0x800CD338u  /* u8, em telas de 256 pixels */
#define X6_LAYOUT_HEIGHT 0x800CD339u /* u8 */
#define X6_LAYOUT_SIZE 0x8008EC10u   /* u16, largura x altura */
#define X6_TILE_HEADS 0x80090E78u    /* [2][6][17]: primeiro quadrado de cada lista do cenário */
#define X6_TILE_MODES 0x800CC870u    /* [2][6][17]: comando de página de cada lista */
#define X6_HUD_PLACES 0x80071DCCu    /* x, y e paleta (u16) de cada peça do HUD */
#define X6_EFFECT_OBJECTS 0x8009B7B0u /* gatilhos e efeitos de fase, nunca desenhados */
#define X6_EFFECT_COUNT 96u
#define X6_EFFECT_SIZE 0x30u
#define X6_ENEMIES 0x8008EF48u /* ligado, tipo, subtipo, ... */
#define X6_ENEMY_COUNT 48u
#define X6_ENEMY_SIZE 0x9Cu
#define X6_SCENERY 0x800C1220u /* objetos de cenário: portas, plataformas */
#define X6_SCENERY_COUNT 80u
#define X6_SCENERY_SIZE 0xA4u
#define X6_RECORD_LISTS 0x8007349Cu /* [fase][2]: lista de objetos de cada trecho */
#define X6_FIXED_LISTS 0x80073554u  /* [fase][2]: os que existem desde o começo da fase */
#define X6_RECORD_SIZE 8u
#define X6_RECORD_END 0x0Fu /* espécie (+3) do fim de uma lista */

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
#define X6_GAME_CHOSEN 0x26u   /* chefe da fase escolhida, de 1 a 8 */
#define X6_GAME_LIVES 0x39u
#define X6_GAME_MAX_HP 0x5Bu   /* do X e, em seguida, do Zero */
#define X6_GAME_TANKS 0x63u    /* dois de vida e o das armas; 0x80: tem, e quanto guarda */
#define X6_GAME_ITEMS 0x6Au    /* u16; 0x8000: EX Tank */
#define X6_GAME_WHO 0x38u        /* 0: X; 1: Zero */
#define X6_GAME_RANK 0x8Du       /* do X e, em seguida, do Zero; 7: D, 0: UH */
#define X6_GAME_BOSS_LEVEL 0x8Fu /* 0 a 3 */
#define X6_GAME_REPLOIDS 0xD8u /* 128 estados de 4 bits */
#define X6_REPLOID_COUNT 128u
enum { X6_REPLOID_WAITING = 0, X6_REPLOID_RESCUED = 2, X6_REPLOID_DEAD = 3, X6_REPLOID_LOST = 4 };

#define X6_FRAME_COUNTER 0x80097420u /* quadros de jogo */
#define X6_SHEET_FILE 0x1F80003Cu    /* onde está o arquivo de desenhos do personagem */

/* Fases que não são fases: 0x0B cenas, 0x0D a 0x0F telas. */
enum { X6_STAGE_INTRO = 0, X6_STAGE_SCENE = 0x0B, X6_STAGE_SELECT = 0x0D, X6_STAGE_REPORT = 0x0F, X6_STAGE_SECRET = 0x13 };

#endif

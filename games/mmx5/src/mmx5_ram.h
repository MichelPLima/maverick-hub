/* Endereços da RAM do X5 (SLUS-01334) usados pelas melhorias, os mesmos com o
 * mod Tweaks. O que cada um guarda está em docs/context/mmx5-motor.md. */
#ifndef MMX5_RAM_H
#define MMX5_RAM_H

#include "xps.h"

/* engine_obj */
#define X5_ENGINE 0x800D1C00u
#define X5_STAGE (X5_ENGINE + XPS_STAGE)
#define X5_AREA (X5_ENGINE + XPS_AREA)
#define X5_CHARACTER (X5_ENGINE + 0x44u) /* 0: X, 1: Zero */
#define X5_ARMOR_WORN (X5_ENGINE + 0x49u) /* 0 nenhuma, 1 Fourth, 2 Falcon, 3 Gaea, 4 Ultimate */
/* Estados do jogo, o valor de X5_ENGINE. */
#define X5_STATE_BASE 3
#define X5_STATE_SELECT 4 /* escolha de fase */
#define X5_STATE_DATA 7   /* carrega os dados do personagem e segue para a fase */
#define X5_PLAYING 0x0A   /* fase em andamento */
#define X5_STATE_SCENE 0x14 /* cenas da história; 0x13 prepara */

#define X5_GAME_LEVEL 0xA0u /* dificuldade do menu do jogo: 0 fácil, 1 normal, 2 difícil */
#define X5_BOSS_MAX_HP (X5_ENGINE + 0xA2u)

#define X5_PLAYER 0x8009A0A0u
#define X5_PLAYER_RIDE 0xD5u /* veículo em que o jogador está; >= 0: nenhum */
#define X5_RIDE_BIKE (-1)
#define X5_RIDE_ARMOR (-2)
#define X5_BIKE 0x800D1DC0u /* a moto e a armadura de combate: vida em +0x5C */
#define X5_ARMOR 0x800D1E70u
#define X5_MAIN_OBJECTS 0x80092090u /* inimigos e chefes */
#define X5_MAIN_COUNT 48u
#define X5_MAIN_SIZE 0x9Cu
#define X5_CHARGE_OBJECTS 0x800942A8u /* dois, de 0x50 bytes: o brilho da carga em volta do X */
#define X5_VISUAL_OBJECTS 0x80094398u /* explosões, poeira, brilhos: não batem em nada */
#define X5_VISUAL_COUNT 96u
#define X5_VISUAL_SIZE 0x70u
#define X5_SHOT_OBJECTS 0x80096D98u /* tiros dos inimigos */
#define X5_WEAPON_OBJECTS 0x80098120u /* tiros e golpes do jogador */
#define X5_WEAPON_COUNT 32u
#define X5_WEAPON_SIZE 0x9Cu
#define X5_MISC_OBJECTS 0x800D1F40u
#define X5_QUAD_OBJECTS 0x8009F9A0u /* figuras sem textura: raios, luzes, faixas */
#define X5_EFFECT_OBJECTS 0x8009E7A0u /* gatilhos e efeitos de fase, nunca desenhados */
#define X5_EFFECT_COUNT 96u
#define X5_EFFECT_SIZE 0x30u
#define X5_RECORD_LISTS 0x80072EACu /* [fase][2]: lista de objetos de cada trecho */
#define X5_LAYERS 0x8009A1F8u /* três, de 0x54 bytes */
#define X5_DRAW_INFO 0x8009E794u /* ponteiro: DISPENV, DRAWENV e a lista de ordenação em +0x70 */
#define X5_TILE_CACHE 0x800A51A8u /* [3][32][32], u16 */
#define X5_LAYOUT_WIDTH 0x800D1DBCu /* u8, em blocos de 256 pixels */
#define X5_LAYOUT_HEIGHT 0x800D1DBDu /* u8 */
#define X5_LAYOUT_SIZE 0x80091D58u /* u16, largura x altura */
#define X5_TILE_HEADS 0x80093F78u /* [2][6][17]: primeiro quadrado de cada lista do cenário */
#define X5_TILE_MODES 0x800D15A0u /* [2][6][17]: comando de página de cada lista */
#define X5_FRAME_COUNTER 0x8009A420u /* quadros de jogo */
#define X5_HUD_PLACES 0x8007183Cu /* x, y e paleta (u16) de cada peça do HUD */

#endif

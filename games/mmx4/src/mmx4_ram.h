/* Endereços da RAM do X4 (SLUS-00561) usados pelas melhorias. O que cada um
 * guarda está em docs/context/mmx4-motor.md. */
#ifndef MMX4_RAM_H
#define MMX4_RAM_H

#include "psx.h"

/* engine_obj */
#define X4_ENGINE 0x801721C0u
#define X4_STAGE (X4_ENGINE + 0x0Cu)
#define X4_AREA (X4_ENGINE + 0x0Du)
#define X4_CHARACTER (X4_ENGINE + 0x43u) /* 0: X, 1: Zero */
#define X4_BOSS_ON (X4_ENGINE + 0x24u) /* a barra de energia do chefe está na tela */

#define X4_PLAYER 0x801418C8u
#define X4_RIDE 0x80173A30u /* moto (tipo 0) ou armadura de combate (tipo 1) */
#define X4_MAIN_OBJECTS 0x8013BED0u /* inimigos e chefes */
#define X4_MAIN_COUNT 48u
#define X4_MAIN_SIZE 0x9Cu
#define X4_CHARGE_OBJECTS 0x8013E470u /* dois, de 0x50 bytes: o brilho da carga em volta do X */
#define X4_SHOT_OBJECTS 0x8013F328u /* tiros dos inimigos */
#define X4_ITEM_OBJECTS 0x80165A30u
#define X4_MISC_OBJECTS 0x80173CA0u
#define X4_QUAD_OBJECTS 0x801435B0u /* figuras sem textura: raios, luzes, faixas */
#define X4_VISUAL_OBJECTS 0x8013E510u /* explosões, poeira, brilhos: não batem em nada */
#define X4_VISUAL_COUNT 32u
#define X4_VISUAL_SIZE 0x70u
#define X4_WEAPON_OBJECTS 0x801406F8u /* tiros e golpes do jogador */
#define X4_WEAPON_COUNT 16u
#define X4_WEAPON_SIZE 0x9Cu
#define X4_EFFECT_OBJECTS 0x80142F98u /* gatilhos e efeitos de fase, nunca desenhados */
#define X4_EFFECT_COUNT 32u
#define X4_EFFECT_SIZE 0x30u
#define X4_RECORD_LISTS 0x800F43C8u /* [13][2]: lista de objetos de cada trecho */
#define X4_LAYERS 0x801419B0u /* três, de 0x54 bytes */
#define X4_LAYER_SIZE 0x54u
#define X4_DRAW_INFO 0x80142F80u /* ponteiro: DISPENV, DRAWENV e a lista de ordenação em +0x70 */
#define X4_TILE_CACHE 0x801441C8u /* [3][32][32], u16 */
#define X4_LAYOUT_WIDTH 0x80172224u /* u8, em blocos de 256 pixels */
#define X4_LAYOUT_HEIGHT 0x80173A28u /* u8 */
#define X4_LAYOUT_SIZE 0x8013BD48u /* u16, largura x altura */
#define X4_TILE_HEADS 0x8013E2F0u /* [2][6][8]: primeiro quadrado de cada lista do cenário */
#define X4_TILE_MODES 0x80171EB0u /* [2][6][8]: comando de página de cada lista */

#define X4_FRAME_COUNTER 0x80141BD8u /* quadros de jogo */

/* scratchpad */
#define X4_SP_BUFFER 0x1F800000u
#define X4_SP_TILEMAP 0x1F800004u
#define X4_SP_TILE_PIXELS 0x1F800008u
#define X4_SP_TILE_ATTRS 0x1F80000Cu
#define X4_SP_OBJ_CURSOR 0x1F800100u
#define X4_SP_TILE_CURSOR 0x1F800108u
#define X4_SP_GAUGE_CURSOR 0x1F800110u

static inline uint8_t x4_u8(const Psx *p, uint32_t a) {
  return (a & 0x1FFFFC00u) == 0x1F800000u ? p->scratch[a & 0x3FFu] : p->ram[a & 0x1FFFFFu];
}
static inline uint16_t x4_u16(const Psx *p, uint32_t a) { return (uint16_t)(x4_u8(p, a) | x4_u8(p, a + 1) << 8); }
static inline int16_t x4_s16(const Psx *p, uint32_t a) { return (int16_t)x4_u16(p, a); }
static inline uint32_t x4_u32(const Psx *p, uint32_t a) { return x4_u16(p, a) | (uint32_t)x4_u16(p, a + 2) << 16; }

/* Coloca fn no começo de uma rotina do jogo e guarda em orig a que estava lá
 * (NULL: interpretada). O gancho termina com x4_original. */
static inline void x4_hook(PsxBlockFn *table, uint32_t addr, PsxBlockFn fn, PsxBlockFn *orig) {
  PsxBlockFn *at = &table[(addr & 0x1FFFFFu) >> 2];
  if (*at == fn) return;
  *orig = *at;
  *at = fn;
}
/* Roda uma rotina do jogo inteira, com os argumentos já nos registradores, e
 * volta para cá. fn: a original, se addr tem gancho. ra: o que o registrador
 * tem que valer depois. */
static inline void x4_call(Psx *p, uint32_t addr, PsxBlockFn fn, uint32_t ra) {
  const uint32_t trap = 0x1FFFFFF0u; /* endereço sem nada: ninguém mais desvia para ele */
  p->r[31] = trap;
  p->pc = addr;
  if (fn) fn(p);
  else psx_interp_block(p);
  while (p->pc != trap) psx_step(p);
  p->pc = p->r[31] = ra;
}
static inline void x4_original(Psx *p, PsxBlockFn orig) {
  if (orig) orig(p);
  else psx_interp_block(p);
}

#endif

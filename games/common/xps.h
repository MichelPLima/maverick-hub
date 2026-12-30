/*
 * O que o X4, o X5 e o X6 têm em comum. Os três rodam o mesmo motor, com as
 * mesmas estruturas em endereços diferentes: cada jogo descreve os dele num
 * XpsGame (games/<jogo>/src/<jogo>_engine.c) e as melhorias de imagem usam
 * essa tabela.
 */
#ifndef XPS_H
#define XPS_H

#include <stddef.h>

#include "psx.h"

/* --- memória ---------------------------------------------------------------------- */

static inline uint8_t xps_u8(const Psx *p, uint32_t a) {
  return (a & 0x1FFFFC00u) == 0x1F800000u ? p->scratch[a & 0x3FFu] : p->ram[a & 0x1FFFFFu];
}
static inline int8_t xps_s8(const Psx *p, uint32_t a) { return (int8_t)xps_u8(p, a); }
static inline uint16_t xps_u16(const Psx *p, uint32_t a) { return (uint16_t)(xps_u8(p, a) | xps_u8(p, a + 1) << 8); }
static inline int16_t xps_s16(const Psx *p, uint32_t a) { return (int16_t)xps_u16(p, a); }
static inline uint32_t xps_u32(const Psx *p, uint32_t a) { return xps_u16(p, a) | (uint32_t)xps_u16(p, a + 2) << 16; }

/* --- ganchos ---------------------------------------------------------------------- */

/* Coloca fn no começo de uma rotina do jogo e guarda em orig a que estava lá
 * (NULL: interpretada). O gancho termina com xps_original. */
static inline void xps_hook(PsxBlockFn *table, uint32_t addr, PsxBlockFn fn, PsxBlockFn *orig) {
  PsxBlockFn *at = &table[(addr & 0x1FFFFFu) >> 2];
  if (*at == fn) return;
  *orig = *at;
  *at = fn;
}
/* Roda uma rotina do jogo inteira, com os argumentos já nos registradores, e
 * volta para cá. fn: a original, se addr tem gancho. ra: o que o registrador
 * tem que valer depois. */
static inline void xps_call(Psx *p, uint32_t addr, PsxBlockFn fn, uint32_t ra) {
  const uint32_t trap = 0x1FFFFFF0u; /* endereço sem nada: ninguém mais desvia para ele */
  p->r[31] = trap;
  p->pc = addr;
  if (fn) fn(p);
  else psx_interp_block(p);
  while (p->pc != trap) psx_step(p);
  p->pc = p->r[31] = ra;
}
/* O mesmo, sem gastar tempo do console. Só para rotinas que fazem conta na RAM
 * e no scratchpad: lá dentro nenhuma interrupção chega. */
static inline void xps_call_free(Psx *p, uint32_t addr, PsxBlockFn fn, uint32_t ra) {
  const uint64_t cycles = p->cycles, next = p->next_event;
  p->next_event = UINT64_MAX;
  xps_call(p, addr, fn, ra);
  p->cycles = cycles;
  p->next_event = next;
}
static inline void xps_original(Psx *p, PsxBlockFn orig) {
  if (orig) orig(p);
  else psx_interp_block(p);
}

/* --- estruturas iguais nos três jogos --------------------------------------------- */

/* engine_obj, a partir de XpsGame.engine */
#define XPS_STAGE 0x0Cu
#define XPS_AREA 0x0Du
#define XPS_BOSS_ON 0x24u /* a barra de energia do chefe está na tela */

/* camadas do cenário: três, a partir de XpsGame.layers */
#define XPS_LAYER_SIZE 0x54u

/* objetos: posição em +0xA e +0xE, camada em +0x14 (negativa: a da tela) */

/* scratchpad */
#define XPS_SP_BUFFER 0x1F800000u
#define XPS_SP_TILEMAP 0x1F800004u
#define XPS_SP_TILE_PIXELS 0x1F800008u
#define XPS_SP_TILE_ATTRS 0x1F80000Cu
#define XPS_SP_OBJ_CURSOR 0x1F800100u
#define XPS_SP_TILE_CURSOR 0x1F800108u
#define XPS_SP_GAUGE_CURSOR 0x1F800110u

/* Um trecho da RAM onde o jogo monta primitivas: um por tela. */
typedef struct XpsPool {
  uint32_t base, step, size;
} XpsPool;
enum { XPS_POOL_OBJ, XPS_POOL_TILE, XPS_POOL_HUD, XPS_POOL_GAUGE, XPS_POOLS };

#define XPS_DRAWS 5 /* rotinas que desenham um objeto (a0) */
#define XPS_TEXTS 6 /* rotinas que desenham outra coisa na reserva dos objetos */

typedef enum XpsBackdrop {
  XPS_BACKDROP_NONE,   /* a camada é um cenário comum */
  XPS_BACKDROP_REPEAT, /* as beiras se encaixam: o desenho se repete */
  XPS_BACKDROP_MIRROR  /* não se encaixam: o desenho continua espelhado */
} XpsBackdrop;

typedef struct XpsGame {
  uint32_t engine;
  uint8_t playing; /* estado do engine_obj com a fase em andamento */

  /* cenário */
  uint32_t layers, draw_info; /* draw_info: ponteiro; a lista de ordenação fica em +0x70 */
  uint32_t tile_cache;        /* [3][32][tile_cache_width], u16 */
  uint8_t tile_cache_width;   /* colunas: 32 no X4 e no X5, 64 no X6 */
  uint16_t tile_clut;         /* primeira paleta do cenário */
  uint32_t map_width, map_height, map_size; /* u8 e u8, em blocos de 256 pixels; u16 */
  uint32_t tile_heads;        /* [2][6][tile_pages], u32: primeiro quadrado de cada lista */
  uint32_t tile_modes;        /* [2][6][tile_pages], 8 bytes: comando de página de cada lista */
  uint8_t tile_pages;
  uint8_t order_size;         /* lugares da lista de ordenação */
  uint8_t hud_slot;           /* o lugar do HUD nela: depois de todo o cenário e dos objetos */
  /* Do X5 em diante: seis bits de página, segundo banco de paletas (0x40),
   * quadrado vazio (0xFF) e camadas presas a outra (+0x52 da camada). */
  bool tiles_v2;

  XpsPool pool[XPS_POOLS];

  /* rotinas de desenho (0: o jogo não tem) */
  uint32_t draw_object[XPS_DRAWS], draw_text[XPS_TEXTS];
  uint32_t draw_tiles, draw_blocks; /* a0 = camada */
  uint32_t draw_hud_piece;          /* a0 = lugar */
  uint32_t draw_hud_gauge;          /* a0 = x */

  /* "está na tela?" (xps_wide.c) */
  uint32_t is_far, is_off, update, update_margin, update_far, update_quad;
  uint32_t effects, effects_size; /* gatilhos: ficam com a conta original */

  /* surgimento */
  uint32_t spawn, record_lists;
  uint8_t record_end; /* tipo que marca o fim da lista de registros */

  /* o que é só de cada jogo */
  bool (*hud_piece_right)(const Psx *p, uint32_t place);
  bool (*screen_only)(const Psx *p); /* o cenário é uma figura do tamanho da tela; NULL: nunca */
  /* a camada, rolada até (x, y), é um desenho do tamanho da tela: como ele
   * continua nas margens; NULL: sempre XPS_BACKDROP_NONE */
  XpsBackdrop (*backdrop)(const Psx *p, uint32_t layer, int x, int y);
  bool room_bars; /* as salas de uma tela ficam entre tarjas: os vizinhos delas não estão carregados */
  bool (*front_tiles)(const Psx *p); /* bit 0x80 do quadrado põe a camada 0 na frente (mod); NULL: nunca */
  const struct XpsGlowGame *glow; /* o que é luz (xps_glow.h) */
} XpsGame;

#endif

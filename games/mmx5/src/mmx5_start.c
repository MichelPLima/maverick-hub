/* Ver mmx5_start.h. */
#include "mmx5_start.h"

#include <string.h>

#include "mmx5_ram.h"

#define GAME_INFO 0x800D1F28u /* o que roda fora das fases: +0 tela, +1 passo, +0xA escolha */
#define FADE 0x8009A424u      /* s8: 0 com a tela clara */
#define DEMO 0x8009A428u      /* o título liga e um jogo novo desliga: esconde o HUD e as dicas */
#define SAVE_AREA 0x80070C54u /* o progresso do "Continue" */
#define KEYS 0x8006FAE4u

enum { INFO_MOVIE = 0, INFO_TITLE = 1, INFO_GAME_OVER = 7 };
enum { TITLE_WAITING = 3 }; /* passo do título: esperando a escolha */

typedef enum { IDLE, TITLE, BASE, STAGE } Step;
static struct {
  Step step;
  uint8_t block[MMX5_BLOCK];
  Mmx5Place place;
  bool own_way; /* sem place */
  int frames;
} S;

/* --- progresso ------------------------------------------------------------------ */

/* O que se pega no meio da fase: lugar no bloco e em engine_obj, bytes. Os
 * bits só aparecem e os máximos (bits 0) só sobem. */
static const struct {
  uint16_t block, engine;
  uint8_t size, bits;
} k_items[] = {
    {MMX5_B_HEARTS, 0x80, 4, 0xFF},  {MMX5_B_TANKS, 0x7E, 2, 0xFF},   {MMX5_B_MAX_HP, 0x47, 2, 0},
    {MMX5_B_MAX_WEAPON, 0x53, 2, 0}, {MMX5_B_ULTIMATE, 0x4B, 1, 0xFF}, {MMX5_B_ZERO, 0x4A, 1, 0x10},
    {MMX5_B_CAPSULES, 0xA1, 1, 0xFF},
};

bool mmx5_progress_read(const Psx *p, uint8_t out[MMX5_BLOCK]) {
  const uint8_t state = xps_u8(p, X5_ENGINE);
  if (state < X5_STATE_BASE || state > X5_STATE_SCENE || xps_u8(p, SAVE_AREA) == 0xFF) return false;
  for (uint32_t i = 0; i < MMX5_BLOCK; i++) out[i] = xps_u8(p, SAVE_AREA + i);
  /* Um jogo novo não tem o que o bloco da partida anterior tinha. */
  if (out[MMX5_B_LEVEL] != xps_u8(p, X5_ENGINE + X5_GAME_LEVEL) || out[MMX5_B_BOSSES] & ~xps_u8(p, X5_ENGINE + 0x4C)) return false;
  for (size_t i = 0; i < sizeof(k_items) / sizeof(k_items[0]); i++)
    for (uint32_t k = 0; k < k_items[i].size; k++) {
      const uint8_t bits = k_items[i].bits, now = xps_u8(p, X5_ENGINE + k_items[i].engine + k);
      uint8_t *v = &out[k_items[i].block + k];
      if (bits ? *v & ~now & bits : *v > now) return false;
      *v = bits ? (*v & ~bits) | (now & bits) : now;
    }
  return true;
}

/* --- caminho -------------------------------------------------------------------- */

void mmx5_start(const uint8_t block[MMX5_BLOCK], const Mmx5Place *place) {
  memcpy(S.block, block, MMX5_BLOCK);
  S.own_way = !place;
  if (place) S.place = *place;
  S.step = TITLE;
  S.frames = 0;
}

void mmx5_start_cancel(void) { S.step = IDLE; }
bool mmx5_start_busy(void) { return S.step != IDLE; }

static void write_save_area(Psx *p) {
  const bool keys = S.block[MMX5_B_KEYS] || S.block[MMX5_B_KEYS + 1]; /* sem botões guardados, ficam os do jogo */
  for (uint32_t i = 0; i < MMX5_BLOCK; i++) {
    const bool key = i >= MMX5_B_KEYS && i < MMX5_B_KEYS + 32;
    psx_wr8(p, SAVE_AREA + i, key && !keys ? xps_u8(p, KEYS + i - MMX5_B_KEYS) : S.block[i], 0);
  }
}

uint16_t mmx5_start_drive(Psx *p) {
  const uint8_t state = xps_u8(p, X5_ENGINE);
  S.frames++;
  switch (S.step) {
  case TITLE:
    if (xps_u8(p, GAME_INFO) == INFO_MOVIE) /* START pula o filme */
      return S.frames % 40 >= 10 && S.frames % 40 < 13 ? 1u << PSX_START : 0;
    if (xps_u8(p, GAME_INFO) == INFO_TITLE && xps_u8(p, GAME_INFO + 1) == TITLE_WAITING && !xps_u8(p, FADE)) {
      write_save_area(p);
      psx_wr8(p, DEMO, 0, 0);
      psx_wr16(p, GAME_INFO + 0xA, 0, 0); /* "Continue" */
      psx_wr32(p, GAME_INFO, INFO_GAME_OVER | 2u << 8, 0); /* passo 2: a escolha foi feita */
      S.step = BASE;
    }
    return 0;
  case BASE:
    if (state != X5_STATE_BASE && state != X5_STATE_SELECT && state != X5_STATE_SCENE - 1 && state != X5_STATE_SCENE) return 0;
    if (S.own_way) {
      S.step = IDLE;
      return 0;
    }
    psx_wr8(p, X5_CHARACTER, S.place.character, 0);
    psx_wr8(p, X5_ARMOR_WORN, S.place.armor, 0);
    psx_wr8(p, X5_STAGE, S.place.stage, 0);
    psx_wr8(p, X5_AREA, S.place.area, 0);
    psx_wr32(p, X5_ENGINE, X5_STATE_DATA, 0);
    S.step = STAGE;
    return 0;
  case STAGE: /* a carga zera o ponto de retorno, lido no fim dela */
    if (state == X5_PLAYING) S.step = IDLE;
    else psx_wr8(p, X5_ENGINE + 0x1D, S.place.checkpoint, 0);
    return 0;
  default: return 0;
  }
}

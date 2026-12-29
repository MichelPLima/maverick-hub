/* Ver mmx4_start.h. */
#include "mmx4_start.h"

#include "mmx4_ram.h"

#define GAME_INFO 0x80173C70u /* o que roda antes das fases: +0 tela, +1 passo */
#define TRANSITION 0x80141BDCu /* +3: a escolha do menu */
#define SAVE_AREA 0x800F1D90u /* o progresso do "Continue" */
#define KEYS 0x800EE430u

enum { INFO_MOVIE = 0, INFO_TITLE = 1, INFO_GAME_OVER = 7 };
enum { ENGINE_BASE = 3, ENGINE_LOAD = 4, ENGINE_PLAY = 6 };

typedef enum { IDLE, TITLE, BASE, STAGE } Step;
static struct {
  Step step;
  Mmx4Progress progress;
  int stage, area, checkpoint;
  int frames;
} S;

void mmx4_progress_read(const Psx *p, Mmx4Progress *out) {
  out->character = x4_u8(p, X4_CHARACTER);
  out->max_hp = x4_u8(p, X4_ENGINE + 0x46);
  out->armor = x4_u8(p, X4_ENGINE + 0x47);
  out->arm = x4_u8(p, X4_ENGINE + 0x48);
  out->bosses = x4_u8(p, X4_ENGINE + 0x59);
  out->upgrades = x4_u16(p, X4_ENGINE + 0x5A);
  out->story = x4_u8(p, X4_ENGINE + 0x5F);
  out->secret_armor = x4_u8(p, X4_ENGINE + 0x37);
  for (uint32_t i = 0; i < 16; i++) out->keys[i] = x4_u16(p, KEYS + i * 2);
}

static void write_save_area(Psx *p) {
  const Mmx4Progress *v = &S.progress;
  psx_wr8(p, SAVE_AREA + 0, v->character, 0);
  psx_wr8(p, SAVE_AREA + 1, v->max_hp, 0);
  psx_wr8(p, SAVE_AREA + 2, v->arm, 0);
  psx_wr8(p, SAVE_AREA + 3, v->armor, 0);
  psx_wr8(p, SAVE_AREA + 4, v->bosses, 0);
  psx_wr8(p, SAVE_AREA + 5, v->story, 0);
  psx_wr16(p, SAVE_AREA + 6, v->upgrades, 0);
  /* Sem botões guardados, ficam os do jogo. */
  for (uint32_t i = 0; i < 16; i++) psx_wr16(p, SAVE_AREA + 8 + i * 2, v->keys[0] ? v->keys[i] : x4_u16(p, KEYS + i * 2), 0);
  psx_wr8(p, SAVE_AREA + 0x28, 1, 0);
  psx_wr8(p, SAVE_AREA + 0x29, v->secret_armor, 0);
}

void mmx4_start(const Mmx4Progress *progress, int stage, int area, int checkpoint) {
  S.progress = *progress;
  S.stage = stage;
  S.area = area;
  S.checkpoint = checkpoint;
  S.step = TITLE;
  S.frames = 0;
}

void mmx4_start_cancel(void) { S.step = IDLE; }
bool mmx4_start_busy(void) { return S.step != IDLE; }

uint16_t mmx4_start_drive(Psx *p) {
  const uint8_t engine = x4_u8(p, X4_ENGINE);
  S.frames++;
  switch (S.step) {
  case TITLE:
    if (x4_u8(p, GAME_INFO) == INFO_MOVIE) /* START pula o filme */
      return S.frames % 40 >= 10 && S.frames % 40 < 13 ? 1u << PSX_START : 0;
    if (x4_u8(p, GAME_INFO) == INFO_TITLE && x4_u8(p, GAME_INFO + 1) == 1) { /* a tela já carregou */
      write_save_area(p);
      psx_wr8(p, TRANSITION + 3, 0, 0); /* "Continue" */
      psx_wr32(p, GAME_INFO, INFO_GAME_OVER | 2u << 8, 0); /* passo 2: a escolha foi feita */
      S.step = BASE;
    }
    return 0;
  case BASE:
    if (engine != ENGINE_BASE) return 0;
    if (S.stage < 0) {
      S.step = IDLE;
      return 0;
    }
    psx_wr8(p, X4_STAGE, (uint32_t)S.stage, 0);
    psx_wr8(p, X4_AREA, (uint32_t)S.area, 0);
    psx_wr32(p, X4_ENGINE, ENGINE_LOAD, 0);
    S.step = STAGE;
    return 0;
  case STAGE: /* a carga zera o ponto de retorno, lido no fim dela */
    if (engine == ENGINE_PLAY) S.step = IDLE;
    else psx_wr8(p, X4_ENGINE + 0x1D, (uint32_t)S.checkpoint, 0);
    return 0;
  default: return 0;
  }
}

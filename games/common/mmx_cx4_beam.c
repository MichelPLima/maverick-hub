/* Fachos de luz no widescreen: ver mmx_cx4_beam.h. */
#include "mmx_cx4_beam.h"

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "cx4/cx4.h"
#include "mmx_wide.h"
#include "mmx_window.h"
#include "ppu_wide.h"

/* O programa do trapézio, igual nos dois jogos: página 4 a partir de $02:8000. */
#define CX4_BEAM 0x028800
#define CX4_BEAM_START 0x00
#define CX4_BEAM_LINE 0x40    /* as duas beiras prontas: R12 e R13 (x no mapa, 16.8), R14 = câmera, R10 = destino */
#define CX4_BEAM_LEFT 0x800   /* na RAM do chip: uma linha por byte, esquerda e, 256 depois, direita */

#define RAM_HDMA 0x08D1 /* lista dos canais de HDMA (mmx_window.h) */

#define LINES MMX_WINDOW_LINES
#define TABLES 3 /* o jogo alterna duas tabelas na WRAM: a mostrada pode ser a do quadro anterior */

enum { LEFT, RIGHT, SIDES };
/* O que o chip grava na linha em que a janela fica fechada. */
static const uint8_t k_closed[SIDES] = {0xFF, 0};
/* Linha sem facho: fechada também na margem. */
static const int16_t k_none[SIDES] = {INT16_MAX, INT16_MIN};

typedef struct Beam {
  bool valid;
  uint8_t reg[SIDES][256]; /* como o chip gravou */
  int16_t x[SIDES][256];   /* sem corte, em x da tela de 256 */
} Beam;

static Beam s_beam[TABLES];
static int s_newest;
static PpuWideWindow s_lines[LINES];
static int s_flip; /* como a tabela foi copiada para a tela na última vez: ver find_edge */

static int clamp8(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

static bool on_beam_start(void *u) {
  (void)u;
  s_newest = (s_newest + 1) % TABLES;
  Beam *b = &s_beam[s_newest];
  b->valid = true;
  for (int side = 0; side < SIDES; side++) {
    memset(b->reg[side], k_closed[side], sizeof(b->reg[side]));
    for (int i = 0; i < 256; i++) b->x[side][i] = k_none[side];
  }
  return false;
}

static bool on_beam_line(void *u) {
  (void)u;
  int i = (int)cx4_hook_reg(10) - CX4_BEAM_LEFT, cam = (int)cx4_hook_reg(14);
  if (i < 0 || i > 255) return false;
  Beam *b = &s_beam[s_newest];
  int32_t l = (int32_t)cx4_hook_reg(12) - (cam << 8), r = (int32_t)cx4_hook_reg(13) - (cam << 8);
  bool out = r <= 0 || l >= 256 << 8; /* todo fora do 4:3: o chip fecha a janela */
  b->x[LEFT][i] = (int16_t)(l >> 8);
  b->x[RIGHT][i] = (int16_t)(r >> 8);
  b->reg[LEFT][i] = out ? k_closed[LEFT] : (uint8_t)clamp8(l >> 8);
  b->reg[RIGHT][i] = out ? k_closed[RIGHT] : (uint8_t)clamp8(r >> 8);
  return false;
}

/* Linha da tabela do chip que o jogo pôs na linha y da tela: a mesma (flip 0),
 * ou de baixo para cima (flip - y: o facho sai do chão para o céu). */
static int table_line(int flip, int y) { return flip ? flip - y : y; }

/* A beira side da tabela b, copiada com flip, dá os valores de reg? open:
 * conferiu alguma linha com a janela aberta. De baixo para cima, o jogo copia
 * só a metade de cima da tabela. A última linha da tela pode ficar fechada na
 * cópia: o jogo copia 223 linhas no facho do Kaiser Sigma ($05:8D67). */
static bool matches(const Beam *b, int side, int flip, const uint8_t *reg, int lines, bool *open) {
  *open = false;
  int n = flip ? flip / 2 : lines;
  if (n > lines) n = lines;
  for (int y = 0; y < n; y++) {
    if (b->reg[side][table_line(flip, y)] != reg[y]) return y == LINES - 1 && reg[y] == k_closed[side];
    if (reg[y] != k_closed[side]) *open = true;
  }
  return n > 0;
}

/* De que tabela saiu a beira side que está na tela, e como foi copiada. Cada
 * beira é procurada à parte: em quadros alternados o X3 só troca o ponteiro da
 * esquerda ($01:E818 copia 8 bytes dos 14), e a direita fica com a tabela
 * anterior. Com a janela toda fechada qualquer cópia serve: vale a da última
 * vez. */
static const Beam *find_edge(int side, const uint8_t *reg, int lines, int *flip) {
  bool open;
  for (int k = 0; k < TABLES; k++) {
    const Beam *b = &s_beam[(s_newest + TABLES - k) % TABLES];
    if (b->valid && matches(b, side, s_flip, reg, lines, &open)) {
      *flip = s_flip;
      return b;
    }
  }
  for (int k = 0; k < TABLES; k++) {
    const Beam *b = &s_beam[(s_newest + TABLES - k) % TABLES];
    if (!b->valid) continue;
    for (int f = 0; f < 256; f += 2)
      if (matches(b, side, f, reg, lines, &open) && open) {
        *flip = f;
        return b;
      }
  }
  return NULL;
}

void mmx_cx4_beam_before_render(const uint8_t *ram) {
  mmx_window_clear();
  if (mmx_wide_extra() <= 0) return;
  for (int w = 0; w < MMX_WINDOWS; w++) {
    uint8_t reg[SIDES][LINES];
    int n = mmx_window_hdma_lines(ram, RAM_HDMA, w, reg[LEFT], reg[RIGHT]);
    if (n == 0) continue;
    int flip, flip_right;
    const Beam *l = find_edge(LEFT, reg[LEFT], n, &flip), *r = find_edge(RIGHT, reg[RIGHT], n, &flip_right);
    if (!l || !r || flip != flip_right) continue;
    s_flip = flip;
    int count = flip && flip < n ? flip : n;
    for (int y = 0; y < count; y++) {
      int i = table_line(flip, y);
      bool copied = l->reg[LEFT][i] == reg[LEFT][y] && r->reg[RIGHT][i] == reg[RIGHT][y];
      s_lines[y] = (PpuWideWindow){reg[LEFT][y], reg[RIGHT][y], copied ? l->x[LEFT][i] : k_none[LEFT],
                                   copied ? r->x[RIGHT][i] : k_none[RIGHT]};
    }
    ppu_wide_set_window_lines(w, s_lines, count);
    return;
  }
}

void mmx_cx4_beam_reset(void) {
  memset(s_beam, 0, sizeof(s_beam));
  s_flip = 0;
  mmx_window_clear();
}

void mmx_cx4_beam_init(void) {
  mmx_cx4_beam_reset();
  cx4_hooks_add(CX4_BEAM, CX4_BEAM_START, on_beam_start, NULL);
  cx4_hooks_add(CX4_BEAM, CX4_BEAM_LINE, on_beam_line, NULL);
}

/* Lâmpadas dos vaga-lumes no widescreen: ver mmx1_lamp.h. */
#include "mmx1_lamp.h"

#include <stdbool.h>
#include <string.h>

#include "mmx_wide.h"
#include "mmx_window.h"
#include "ppu_wide.h"
#include "snes_frame.h"
#include "snes_hooks.h"

#define HOOK_ON 0x87A6B2    /* CMP #$0100: a lâmpada já está na tela? (A = distância da câmera) */
#define HOOK_TABLE 0x87A7F6 /* começo da tabela da janela deste quadro */
#define HOOK_LINE 0x87A835  /* uma linha (X), antes das contas */
#define HOOK_STORED 0x87A8B0 /* a linha já gravada na tabela */

/* Objeto (D = página dele). */
#define OBJ_CLOSING 0x03 /* a luz está fechando: a posição fica parada */
#define OBJ_X 0x05
#define OBJ_LEFTWARD 0x0B /* 1: a luz vai da lâmpada para a esquerda; 0: para a direita */
#define OBJ_LAMP_DX 0x1E  /* da posição do objeto à lâmpada, com sinal (o jogo soma $E8 em 8 bits) */
#define OBJ_SHRINK 0x1F   /* quanto a ponta de longe já recuou, ao fechar */
#define OBJ_WINDOW 0x2D   /* $40: janela 1; $80: janela 2 */
#define OBJ_CURVE 0x3E    /* a beira redonda da lâmpada, nesta linha */

#define RAM_CAM_X 0x1E4D
#define RAM_HDMA 0x0AA1       /* lista dos canais de HDMA (mmx_window.h) */
#define RAM_LEFT 0x1D000      /* a tabela que o jogo monta: beira esquerda... */
#define RAM_RIGHT 0x1D0FF     /* ...e direita, uma linha por byte */

#define TABLES 3 /* o jogo alterna duas cópias da tabela: a da tela pode ser a do quadro anterior */
#define FAR_EDGE 0x4000

/* Janela fechada, como o jogo grava. */
#define CLOSED_LEFT 0xFF
#define CLOSED_RIGHT 0x00

typedef struct LampTable {
  bool valid;
  PpuWideWindow line[256];
} LampTable;

static LampTable s_table[MMX_WINDOWS][TABLES];
static int s_newest[MMX_WINDOWS];
static int s_lamp_x[MMX_WINDOWS]; /* sem corte, em x da tela de 256 */
static PpuWideWindow s_lines[MMX_WINDOWS][MMX_WINDOW_LINES];

static const PpuWideWindow k_closed = {CLOSED_LEFT, CLOSED_RIGHT, INT16_MAX, INT16_MIN};

static int clamp8(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

static bool on_turn_on(SnesHookCpu *c, void *user) {
  (void)user;
  int extra = mmx_wide_extra(), x = (int16_t)snes_hook_a(c);
  if (extra > 0 && x >= -extra && x < 256 + extra) snes_hook_set_a(c, 0);
  return false;
}

static int window_of(const uint8_t *obj) { return obj[OBJ_WINDOW] == 0x40 ? 0 : 1; }

static bool on_table(SnesHookCpu *c, void *user) {
  (void)user;
  if (mmx_wide_extra() <= 0) return false;
  const uint8_t *ram = snes_frame_wram(), *obj = ram + snes_hook_dp(c);
  int w = window_of(obj);
  if (!obj[OBJ_CLOSING])
    s_lamp_x[w] = (int16_t)(uint16_t)((obj[OBJ_X] | obj[OBJ_X + 1] << 8) + (int8_t)obj[OBJ_LAMP_DX] -
                                      (ram[RAM_CAM_X] | ram[RAM_CAM_X + 1] << 8));
  s_newest[w] = (s_newest[w] + 1) % TABLES;
  LampTable *t = &s_table[w][s_newest[w]];
  t->valid = true;
  for (int y = 0; y < 256; y++) t->line[y] = k_closed;
  return false;
}

static bool on_line(SnesHookCpu *c, void *user) {
  (void)user;
  if (mmx_wide_extra() <= 0) return false;
  const uint8_t *obj = snes_frame_wram() + snes_hook_dp(c);
  int w = window_of(obj), y = snes_hook_x(c), shrink = obj[OBJ_SHRINK], left, right;
  if (y > 255) return false;
  LampTable *t = &s_table[w][s_newest[w]];
  /* Com a lâmpada acima da tela o jogo passa pelas linhas de fora gravando do
   * começo da tabela, e recomeça da linha 0 na primeira de dentro. */
  if (y == 0)
    for (int i = 0; i < 256; i++) t->line[i] = k_closed;
  if (obj[OBJ_LEFTWARD] == 1) {
    left = shrink ? shrink : -FAR_EDGE;
    right = s_lamp_x[w] - obj[OBJ_CURVE];
  } else {
    left = s_lamp_x[w] + obj[OBJ_CURVE];
    right = shrink ? 255 - shrink : FAR_EDGE;
  }
  if (left > right) return false;
  bool inside = right >= 0 && left <= 255;
  t->line[y] = (PpuWideWindow){inside ? (uint8_t)clamp8(left) : CLOSED_LEFT,
                               inside ? (uint8_t)clamp8(right) : CLOSED_RIGHT, (int16_t)left, (int16_t)right};
  return false;
}

static bool on_stored(SnesHookCpu *c, void *user) {
  (void)user;
  if (mmx_wide_extra() <= 0) return false;
  uint8_t *ram = snes_frame_wram();
  int w = window_of(ram + snes_hook_dp(c)), y = snes_hook_x(c);
  if (y > 255) return false;
  const PpuWideWindow *l = &s_table[w][s_newest[w]].line[y];
  ram[RAM_LEFT + y] = l->reg_left;
  ram[RAM_RIGHT + y] = l->reg_right;
  return false;
}

static bool matches(const LampTable *t, const uint8_t *left, const uint8_t *right, int lines) {
  for (int y = 0; y < lines; y++)
    if (t->line[y].reg_left != left[y] || t->line[y].reg_right != right[y]) return false;
  return true;
}

void mmx1_lamp_before_render(const uint8_t *ram) {
  mmx_window_clear();
  if (mmx_wide_extra() <= 0) return;
  for (int w = 0; w < MMX_WINDOWS; w++) {
    uint8_t left[MMX_WINDOW_LINES], right[MMX_WINDOW_LINES];
    int n = mmx_window_hdma_lines(ram, RAM_HDMA, w, left, right);
    for (int k = 0; n && k < TABLES; k++) {
      const LampTable *t = &s_table[w][(s_newest[w] + TABLES - k) % TABLES];
      if (!t->valid || !matches(t, left, right, n)) continue;
      memcpy(s_lines[w], t->line, (size_t)n * sizeof(PpuWideWindow));
      ppu_wide_set_window_lines(w, s_lines[w], n);
      break;
    }
  }
}

void mmx1_lamp_reset(void) {
  memset(s_table, 0, sizeof(s_table));
  mmx_window_clear();
}

void mmx1_lamp_init(void) {
  mmx1_lamp_reset();
  snes_hooks_add(HOOK_ON, on_turn_on, NULL);
  snes_hooks_add(HOOK_TABLE, on_table, NULL);
  snes_hooks_add(HOOK_LINE, on_line, NULL);
  snes_hooks_add(HOOK_STORED, on_stored, NULL);
}

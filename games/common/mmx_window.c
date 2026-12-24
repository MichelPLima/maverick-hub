/* Janelas por linha nas margens: ver mmx_window.h. */
#include "mmx_window.h"

#include <stddef.h>

#include "ppu_wide.h"

#define HDMA_CHANNELS 7
#define HDMA_SIZE 7
#define HDMA_INDIRECT 0x40
#define REG_WINDOW1_LEFT 0x26

static int hdma_lines(const uint8_t *ram, unsigned list, uint8_t reg, uint8_t *out) {
  for (int i = 0; i < HDMA_CHANNELS; i++) {
    const uint8_t *c = ram + list + i * HDMA_SIZE;
    if (!c[0] || c[1] != HDMA_INDIRECT || c[2] != reg || c[5] != 0 || (c[6] & 0xFE) != 0x7E) continue;
    unsigned t = c[3] | c[4] << 8, bank = (unsigned)(c[6] & 1) << 16;
    int n = 0;
    while (t < 0x1FFD && ram[t] && n < MMX_WINDOW_LINES) {
      unsigned count = ram[t] & 0x7F, from = bank | ram[t + 1] | (unsigned)ram[t + 2] << 8;
      if (!(ram[t] & 0x80)) return 0; /* estas janelas mudam a cada linha */
      for (unsigned k = 0; k < count && n < MMX_WINDOW_LINES; k++) out[n++] = ram[(from + k) & 0x1FFFF];
      t += 3;
    }
    return n;
  }
  return 0;
}

int mmx_window_hdma_lines(const uint8_t *ram, unsigned list, int window, uint8_t *left, uint8_t *right) {
  uint8_t reg = (uint8_t)(REG_WINDOW1_LEFT + 2 * window);
  int n = hdma_lines(ram, list, reg, left);
  return n && hdma_lines(ram, list, (uint8_t)(reg + 1), right) == n ? n : 0;
}

void mmx_window_clear(void) {
  for (int w = 0; w < MMX_WINDOWS; w++) ppu_wide_set_window_lines(w, NULL, 0);
}

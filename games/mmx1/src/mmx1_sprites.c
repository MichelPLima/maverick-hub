/* Ganchos do desenho de sprites do X1: ver mmx1_sprites.h. */
#include "mmx1_sprites.h"

#include <stddef.h>

#include "mmx_sprites.h"
#include "snes_frame.h"
#include "snes_hooks.h"

/* Desenho dos sprites de um objeto: $80D6A7 com X = endereço do objeto (D =
 * 0). Cada peça vai para a entrada $E4 & $7F do OAM sombra ($0700, 4 bytes:
 * x, y, tile, atributos), e $E4 anda uma por peça (peça fora da tela não
 * conta). Sai pelo RTS em $80D764 ou, com o OAM cheio, por $80D765. */
#define HOOK_DRAW_OBJECT 0x80D6A7
#define HOOK_DRAW_END 0x80D764
#define HOOK_DRAW_FULL 0x80D765
#define RAM_OAM_NEXT 0x00E4
#define RAM_SHADOW_OAM 0x0700
#define RAM_CAM_X 0x1E4D /* câmera que $80D6A7 desconta da posição */
#define RAM_CAM_Y 0x1E50
#define RAM_MODE 0x00D1    /* 2 da seleção de fases em diante, 128 demonstração */
#define RAM_SUBMODE 0x00D2 /* com $D1 = 2: 4 jogando */
#define RAM_MENU 0x1F24    /* não zero: tela de pausa */

static uint16_t s_obj;
static int s_start = -1;

static uint16_t ram16(const uint8_t *ram, int a) { return (uint16_t)(ram[a] | ram[a + 1] << 8); }

bool mmx1_playing(const uint8_t *ram) {
  return ram && ((ram[RAM_MODE] == 2 && ram[RAM_SUBMODE] == 4) || ram[RAM_MODE] == 128) && !ram[RAM_MENU];
}

static bool on_draw_object(SnesHookCpu *c, void *u) {
  (void)u;
  if (!mmx_sprites_active()) return false;
  s_obj = snes_hook_x(c);
  s_start = snes_frame_wram()[RAM_OAM_NEXT] & 0x7F;
  return false;
}

static bool on_draw_end(SnesHookCpu *c, void *u) {
  (void)c;
  (void)u;
  if (!mmx_sprites_active() || s_start < 0) return false;
  const uint8_t *ram = snes_frame_wram();
  int end = ram[RAM_OAM_NEXT] & 0x7F;
  if (end < s_start) end = 128; /* deu a volta: até o fim do OAM */
  int x = (int16_t)(ram16(ram, s_obj + MMX_OBJ_X) - ram16(ram, RAM_CAM_X));
  int y = (int16_t)(ram16(ram, s_obj + MMX_OBJ_Y) - ram16(ram, RAM_CAM_Y));
  mmx_sprites_drawn(s_start, end, ram + RAM_SHADOW_OAM, s_obj, x, y, ram[s_obj + MMX_OBJ_TYPE],
                    mmx_sprites_tag(s_obj));
  s_start = -1;
  return false;
}

void mmx1_sprites_init(void) {
  snes_hooks_add(HOOK_DRAW_OBJECT, on_draw_object, NULL);
  snes_hooks_add(HOOK_DRAW_END, on_draw_end, NULL);
  snes_hooks_add(HOOK_DRAW_FULL, on_draw_end, NULL);
}

void mmx1_sprites_reset(void) {
  s_start = -1;
  mmx_sprites_reset();
}

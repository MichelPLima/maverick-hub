/* Movimento dos sprites para o quadro do meio do 120 fps: ver mmx_motion.h e
 * docs/context/mmx1-120fps.md. */
#include "mmx_motion.h"

#include <string.h>

#include "mmx_sprites.h"
#include "ppu_wide.h"
#include "snes_frame.h"

#define OBJ_SPACE 0x2000 /* os objetos ficam abaixo de $2000 */
#define MAX_STEP 32      /* mais que isso num quadro: outro objeto na vaga, ou um salto */

static bool s_on;
static bool (*s_playing)(const uint8_t *);
static long s_tick;

/* Última posição na tela de cada objeto (por endereço). */
static struct {
  long tick; /* quadro em que foi vista; 0 = nunca */
  int16_t x, y;
  uint8_t type;
} s_last[OBJ_SPACE];
static long s_mark[OBJ_SPACE]; /* já guardado neste quadro */

/* Fim do vblank (o NMI já mandou o OAM sombra para a PPU), antes da primeira
 * linha: o movimento de cada entrada que ainda é a que o objeto desenhou. */
static void before_render(void *u) {
  (void)u;
  const uint16_t *oam = snes_frame_oam();
  const uint8_t *ram = snes_frame_wram();
  s_tick++;
  if (!oam || !ram || !s_playing || !s_playing(ram)) {
    ppu_interp_set_motion(NULL, NULL);
    return;
  }
  static int16_t motion[128][2];
  static MmxSprite seen[128];
  uint8_t valid[16] = {0};
  int nseen = 0;
  for (int i = 0; i < 128; i++) {
    const MmxSprite *e = mmx_sprites_find(i, (uint32_t)oam[i * 2] | (uint32_t)oam[i * 2 + 1] << 16);
    if (!e || e->obj >= OBJ_SPACE) continue;
    uint16_t obj = e->obj;
    /* Sem posição do quadro anterior (objeto novo ou outro na vaga): parado. */
    int dx = 0, dy = 0;
    if (s_last[obj].tick == s_tick - 1 && s_last[obj].type == e->type) {
      dx = e->x - s_last[obj].x;
      dy = e->y - s_last[obj].y;
      if (dx < -MAX_STEP || dx > MAX_STEP || dy < -MAX_STEP || dy > MAX_STEP) dx = dy = 0;
    }
    motion[i][0] = (int16_t)dx;
    motion[i][1] = (int16_t)dy;
    valid[i >> 3] |= (uint8_t)(1u << (i & 7));
    if (s_mark[obj] != s_tick) {
      s_mark[obj] = s_tick;
      seen[nseen++] = *e;
    }
  }
  /* A posição deste quadro vale para o próximo. */
  for (int k = 0; k < nseen; k++) {
    uint16_t obj = seen[k].obj;
    s_last[obj].tick = s_tick;
    s_last[obj].x = seen[k].x;
    s_last[obj].y = seen[k].y;
    s_last[obj].type = seen[k].type;
  }
  ppu_interp_set_motion(motion, valid);
}

void mmx_motion_init(bool (*playing)(const uint8_t *ram)) { s_playing = playing; }

void mmx_motion_reset(void) {
  memset(s_last, 0, sizeof(s_last));
  memset(s_mark, 0, sizeof(s_mark));
  s_tick = 0;
  ppu_interp_set_motion(NULL, NULL);
}

void mmx_motion_set(bool on) {
  if (on == s_on) return;
  s_on = on;
  mmx_sprites_use(MMX_SPRITES_MOTION, on);
  mmx_sprites_reset();
  mmx_motion_reset();
  snes_frame_set_render_hooks(SNES_FRAME_HOOK_MOTION, on ? before_render : NULL, NULL, NULL);
}

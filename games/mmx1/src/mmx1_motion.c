/* Movimento dos sprites para o quadro do meio do 120 fps: ver mmx1_motion.h e
 * docs/context/mmx1-120fps.md. */
#include "mmx1_motion.h"

#include <stdint.h>
#include <string.h>

#include "ppu_wide.h"
#include "snes_frame.h"
#include "snes_hooks.h"

/* Desenho dos sprites de um objeto (o mesmo de mmx1_glow.c): $80D6A7 com X =
 * endereço do objeto; as peças vão para as entradas a partir de $E4 & $7F do
 * OAM sombra ($0700) e a rotina sai por $80D764 ou, com o OAM cheio, $80D765. */
#define HOOK_DRAW_OBJECT 0x80D6A7
#define HOOK_DRAW_END 0x80D764
#define HOOK_DRAW_FULL 0x80D765
#define RAM_OAM_NEXT 0x00E4
#define RAM_SHADOW_OAM 0x0700
#define OBJ_X 0x05
#define OBJ_Y 0x08
#define OBJ_TYPE 0x0A
#define RAM_CAM_X 0x1E4D /* câmera que $80D6A7 desconta da posição */
#define RAM_CAM_Y 0x1E50
#define RAM_MODE 0x00D1
#define RAM_SUBMODE 0x00D2
#define RAM_MENU 0x1F24
#define OBJ_SPACE 0x2000 /* os objetos ficam abaixo de $2000 */
#define MAX_STEP 32      /* mais que isso num quadro: outro objeto na vaga, ou um salto */

static bool s_on;
static long s_tick;

/* Dono de cada entrada do OAM sombra, o conteúdo dela e a posição do objeto
 * na tela no momento do desenho. Duas gerações: com a CPU acelerada ("Sem
 * lentidão") o jogo desenha o quadro seguinte ainda dentro do vblank, antes
 * de a PPU começar o quadro que recebeu; vale a geração que bate com o OAM da
 * PPU, e a posição é a do desenho, não a da RAM de agora. */
typedef struct Entry {
  uint16_t obj; /* 0 = nenhum */
  uint32_t sig; /* x | y << 8 | tile << 16 | atributos << 24 */
  int16_t x, y;
  uint8_t type;
} Entry;
static Entry s_cur[128], s_prev[128];
static uint16_t s_draw_obj;
static int s_draw_start = -1;

/* Última posição na tela de cada objeto (por endereço). */
static struct {
  long tick; /* quadro em que foi vista; 0 = nunca */
  int16_t x, y;
  uint8_t type;
} s_last[OBJ_SPACE];
static long s_mark[OBJ_SPACE]; /* já guardado neste quadro */

static uint16_t ram16(const uint8_t *ram, int a) { return (uint16_t)(ram[a] | ram[a + 1] << 8); }

static bool playing(const uint8_t *ram) {
  return ram && ((ram[RAM_MODE] == 2 && ram[RAM_SUBMODE] == 4) || ram[RAM_MODE] == 128) && !ram[RAM_MENU];
}

static bool on_draw_object(SnesHookCpu *c, void *u) {
  (void)u;
  if (!s_on) return false;
  s_draw_obj = snes_hook_x(c);
  s_draw_start = snes_frame_wram()[RAM_OAM_NEXT] & 0x7F;
  return false;
}

static bool on_draw_end(SnesHookCpu *c, void *u) {
  (void)c;
  (void)u;
  if (!s_on || s_draw_start < 0) return false;
  const uint8_t *ram = snes_frame_wram();
  int end = ram[RAM_OAM_NEXT] & 0x7F;
  if (end < s_draw_start) end = 128; /* deu a volta: até o fim do OAM */
  uint16_t obj = s_draw_obj < OBJ_SPACE ? s_draw_obj : 0;
  int16_t x = obj ? (int16_t)(ram16(ram, obj + OBJ_X) - ram16(ram, RAM_CAM_X)) : 0;
  int16_t y = obj ? (int16_t)(ram16(ram, obj + OBJ_Y) - ram16(ram, RAM_CAM_Y)) : 0;
  uint8_t type = obj ? ram[obj + OBJ_TYPE] : 0;
  for (int i = s_draw_start; i < end; i++) {
    const uint8_t *e = ram + RAM_SHADOW_OAM + i * 4;
    s_prev[i] = s_cur[i];
    s_cur[i].obj = obj;
    s_cur[i].sig = (uint32_t)e[0] | (uint32_t)e[1] << 8 | (uint32_t)e[2] << 16 | (uint32_t)e[3] << 24;
    s_cur[i].x = x;
    s_cur[i].y = y;
    s_cur[i].type = type;
  }
  s_draw_start = -1;
  return false;
}

/* Fim do vblank (o NMI já mandou o OAM sombra para a PPU), antes da primeira
 * linha: o movimento de cada entrada que ainda é a que o objeto desenhou. */
static void before_render(void *u) {
  (void)u;
  const uint16_t *oam = snes_frame_oam();
  const uint8_t *ram = snes_frame_wram();
  s_tick++;
  if (!oam || !playing(ram)) {
    ppu_interp_set_motion(NULL, NULL);
    return;
  }
  static int16_t motion[128][2];
  static uint16_t seen[128];
  static Entry seen_at[128];
  uint8_t valid[16] = {0};
  int nseen = 0;
  for (int i = 0; i < 128; i++) {
    uint32_t sig = (uint32_t)oam[i * 2] | (uint32_t)oam[i * 2 + 1] << 16;
    const Entry *e = s_cur[i].obj && s_cur[i].sig == sig ? &s_cur[i]
                     : s_prev[i].obj && s_prev[i].sig == sig ? &s_prev[i] : NULL;
    if (!e) continue;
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
    if (s_mark[obj] != s_tick && nseen < 128) {
      s_mark[obj] = s_tick;
      seen_at[nseen] = *e;
      seen[nseen++] = obj;
    }
  }
  /* A posição deste quadro vale para o próximo. */
  for (int k = 0; k < nseen; k++) {
    uint16_t obj = seen[k];
    s_last[obj].tick = s_tick;
    s_last[obj].x = seen_at[k].x;
    s_last[obj].y = seen_at[k].y;
    s_last[obj].type = seen_at[k].type;
  }
  ppu_interp_set_motion(motion, valid);
}

void mmx1_motion_init(void) {
  snes_hooks_add(HOOK_DRAW_OBJECT, on_draw_object, NULL);
  snes_hooks_add(HOOK_DRAW_END, on_draw_end, NULL);
  snes_hooks_add(HOOK_DRAW_FULL, on_draw_end, NULL);
}

void mmx1_motion_reset(void) {
  memset(s_cur, 0, sizeof(s_cur));
  memset(s_prev, 0, sizeof(s_prev));
  memset(s_last, 0, sizeof(s_last));
  memset(s_mark, 0, sizeof(s_mark));
  s_draw_start = -1;
  s_tick = 0;
  ppu_interp_set_motion(NULL, NULL);
}

void mmx1_motion_set(bool on) {
  if (on == s_on) return;
  s_on = on;
  mmx1_motion_reset();
  snes_frame_set_render_hooks(SNES_FRAME_HOOK_MOTION, on ? before_render : NULL, NULL, NULL);
}

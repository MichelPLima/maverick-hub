/* Ganchos do desenho de sprites do X2 e do X3: ver mmx_cx4_sprites.h e
 * docs/context/mmx2-motor.md, "Sprites".
 *
 * No X1 a CPU monta o OAM. No X2 e no X3 ela só enche uma lista na RAM do Cx4,
 * com um objeto por vaga, e o programa do chip desdobra cada objeto nas peças
 * dele. O dono de cada entrada do OAM sai juntando os dois: o gancho da CPU
 * sabe que objeto foi para cada vaga; o do chip, em que entradas a vaga
 * virou. */
#include "mmx_cx4_sprites.h"

#include <stddef.h>
#include <string.h>

#include "cx4/cx4.h"
#include "mmx_margin.h"
#include "mmx_sprites.h"
#include "mmx_wide.h"
#include "snes_frame.h"
#include "snes_hooks.h"

/* A rotina da CPU, com X = objeto, escreve a vaga $6620 da lista em $6220 (16
 * bytes por vaga: x, y, atributos, tile, viradas, endereço do mapa de peças).
 * Programa do chip que monta o OAM: página 0, em $02:8000 da ROM. */
#define CX4_BUILD_OAM 0x028000
#define CX4_OBJECT 0x20     /* começo de uma vaga: R15 = endereço dela, R2 = próxima entrada do OAM (bytes) */
#define CX4_PIECE_X 0x72    /* R6 = x da peça, com sinal; vai gravar no OAM */
#define CX4_PIECE_SKIP 0xBD /* próxima peça (o caminho do recorte em y) */
#define CX4_FINISH 0xDA     /* acabaram as vagas */
#define CX4_FULL 0xEC       /* OAM cheio (ou fim) */
#define CX4_LIST 0x220      /* a lista, na RAM do chip: 16 bytes por vaga */
#define CX4_LIST_COUNT 0x620
#define CX4_OAM 0x000       /* o OAM sombra, na RAM do chip */
#define LIST_MAX 64
#define PIECE_MAX 16        /* tamanho da maior peça */

#define RAM_CAM_X 0x1E5D   /* câmera dos sprites */
#define RAM_CAM_Y 0x1E60
#define RAM_MODE 0x00D0    /* 0 abertura, título e demonstração, 2 da seleção de fases em diante */
#define RAM_SUBMODE 0x00D1 /* com $D0 = 2: 4 jogando */
#define RAM_MENU 0x1F37    /* não zero: tela de pausa */
#define RAM_PLAYER 0x09D8  /* objeto do X: +0 vivo */

bool mmx_cx4_playing(const uint8_t *ram) {
  if (!ram || ram[RAM_MENU]) return false;
  return (ram[RAM_MODE] == 2 && ram[RAM_SUBMODE] == 4) || (ram[RAM_MODE] == 0 && ram[RAM_PLAYER]);
}

/* ---- o dono de cada entrada do OAM ---- */

typedef struct Listed {
  uint16_t obj;
  int16_t x, y;
  uint8_t type, tag;
} Listed;
static Listed s_list[LIST_MAX];
static int s_open = -1; /* vaga que o chip está desdobrando */
static int s_first;     /* primeira entrada do OAM dela */

static uint16_t ram16(const uint8_t *ram, int a) { return (uint16_t)(ram[a] | ram[a + 1] << 8); }

static bool on_list_object(SnesHookCpu *c, void *u) {
  (void)u;
  if (!mmx_sprites_active()) return false;
  int i = cx4_ram()[CX4_LIST_COUNT];
  if (i >= LIST_MAX) return false;
  const uint8_t *ram = snes_frame_wram();
  uint16_t obj = snes_hook_x(c);
  Listed *l = &s_list[i];
  l->obj = obj;
  l->x = (int16_t)(ram16(ram, obj + MMX_OBJ_X) - ram16(ram, RAM_CAM_X));
  l->y = (int16_t)(ram16(ram, obj + MMX_OBJ_Y) - ram16(ram, RAM_CAM_Y));
  l->type = ram[obj + MMX_OBJ_TYPE];
  l->tag = mmx_sprites_tag(obj);
  return false;
}

static void close_object(void) {
  if (s_open < 0) return;
  const Listed *l = &s_list[s_open];
  mmx_sprites_drawn(s_first, (int)(cx4_hook_reg(2) >> 2), cx4_ram() + CX4_OAM, l->obj, l->x, l->y, l->type, l->tag);
  s_open = -1;
}

static bool on_chip_object(void *u) {
  (void)u;
  if (!mmx_sprites_active()) return false;
  close_object();
  unsigned i = (cx4_hook_reg(15) - CX4_LIST) >> 4;
  if (i < LIST_MAX) {
    s_open = (int)i;
    s_first = (int)(cx4_hook_reg(2) >> 2);
  }
  return false;
}

static bool on_chip_end(void *u) {
  (void)u;
  close_object();
  return false;
}

void mmx_cx4_sprites_init(uint32_t hook_list_object) {
  mmx_cx4_sprites_reset();
  snes_hooks_add(hook_list_object, on_list_object, NULL);
  cx4_hooks_add(CX4_BUILD_OAM, CX4_OBJECT, on_chip_object, NULL);
  cx4_hooks_add(CX4_BUILD_OAM, CX4_FINISH, on_chip_end, NULL);
  cx4_hooks_add(CX4_BUILD_OAM, CX4_FULL, on_chip_end, NULL);
}

void mmx_cx4_sprites_reset(void) {
  s_open = -1;
  memset(s_list, 0, sizeof(s_list));
  mmx_sprites_reset();
}

/* ---- recorte em x no widescreen ----------------------------------------------
 * O chip recorta as peças em y, mas não em x: grava só os 9 bits de baixo. No
 * 4:3 não aparece, porque quem está longe da tela nem entra na lista; com as
 * checagens de "na tela?" alargadas, uma peça em x 430 daria a volta e
 * apareceria na margem esquerda. O gancho no chip faz em x o mesmo recorte que
 * ele faz em y. */

static bool s_hidden[LIST_MAX]; /* o objeto da vaga não mostra peças na margem */

static bool on_clip_object(SnesHookCpu *c, void *u) {
  (void)u;
  if (mmx_wide_extra() <= 0) return false;
  int i = cx4_ram()[CX4_LIST_COUNT];
  if (i < LIST_MAX) s_hidden[i] = mmx_margin_hides(c, snes_hook_x(c));
  return false;
}

static bool on_chip_piece(void *u) {
  (void)u;
  int e = mmx_wide_extra();
  if (e <= 0) return false;
  int x = (int)cx4_hook_reg(6);
  if (x & 0x800000) x -= 0x1000000;
  unsigned i = (cx4_hook_reg(15) - CX4_LIST) >> 4;
  if (i < LIST_MAX && s_hidden[i]) e = 0; /* só o que o 4:3 mostraria */
  if (x > -PIECE_MAX - e && x < 256 + e) return false;
  cx4_hook_jump(CX4_PIECE_SKIP);
  return true;
}

void mmx_cx4_clip_init(uint32_t hook_list_object) {
  snes_hooks_add(hook_list_object, on_clip_object, NULL);
  cx4_hooks_add(CX4_BUILD_OAM, CX4_PIECE_X, on_chip_piece, NULL);
}

void mmx_cx4_clip_reset(void) { memset(s_hidden, 0, sizeof(s_hidden)); }

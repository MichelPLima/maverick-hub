/* Ganchos do desenho de sprites do X2: ver mmx2_sprites.h e
 * docs/context/mmx2-motor.md, "Sprites".
 *
 * No X1 a CPU monta o OAM. No X2 ela só enche uma lista na RAM do Cx4, com um
 * objeto por vaga, e o programa do chip desdobra cada objeto nas peças dele.
 * O dono de cada entrada do OAM sai juntando os dois: o gancho da CPU sabe
 * que objeto foi para cada vaga; o do chip, em que entradas a vaga virou. */
#include "mmx2_sprites.h"

#include <stddef.h>
#include <string.h>

#include "cx4/cx4.h"
#include "mmx_sprites.h"
#include "snes_frame.h"
#include "snes_hooks.h"

/* $00:D42A, com X = objeto: escreve a vaga $6620 da lista em $6220 (16 bytes
 * por vaga: x, y, atributos, tile, viradas, endereço do mapa de peças). */
#define HOOK_LIST_OBJECT 0x00D42A
/* Programa do chip que monta o OAM: página 0, em $02:8000 da ROM. */
#define CX4_BUILD_OAM 0x028000
#define CX4_OBJECT 0x20  /* começo de uma vaga: R15 = endereço dela, R2 = próxima entrada do OAM (bytes) */
#define CX4_FINISH 0xDA  /* acabaram as vagas */
#define CX4_FULL 0xEC    /* OAM cheio (ou fim) */
#define CX4_LIST 0x220   /* a lista, na RAM do chip */
#define CX4_LIST_COUNT 0x620
#define CX4_OAM 0x000    /* o OAM sombra, na RAM do chip */
#define LIST_MAX 64

#define RAM_CAM_X 0x1E5D /* câmera dos sprites */
#define RAM_CAM_Y 0x1E60
#define RAM_MODE 0x00D0    /* 0 abertura, título e demonstração, 2 da seleção de fases em diante */
#define RAM_SUBMODE 0x00D1 /* com $D0 = 2: 4 jogando */
#define RAM_MENU 0x1F37    /* não zero: tela de pausa */
#define RAM_PLAYER 0x09D8  /* objeto do X: +0 vivo */

typedef struct Listed {
  uint16_t obj;
  int16_t x, y;
  uint8_t type, tag;
} Listed;
static Listed s_list[LIST_MAX];
static int s_open = -1; /* vaga que o chip está desdobrando */
static int s_first;     /* primeira entrada do OAM dela */

static uint16_t ram16(const uint8_t *ram, int a) { return (uint16_t)(ram[a] | ram[a + 1] << 8); }

bool mmx2_playing(const uint8_t *ram) {
  if (!ram || ram[RAM_MENU]) return false;
  return (ram[RAM_MODE] == 2 && ram[RAM_SUBMODE] == 4) || (ram[RAM_MODE] == 0 && ram[RAM_PLAYER]);
}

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

void mmx2_sprites_init(void) {
  mmx2_sprites_reset();
  snes_hooks_add(HOOK_LIST_OBJECT, on_list_object, NULL);
  cx4_hooks_add(CX4_BUILD_OAM, CX4_OBJECT, on_chip_object, NULL);
  cx4_hooks_add(CX4_BUILD_OAM, CX4_FINISH, on_chip_end, NULL);
  cx4_hooks_add(CX4_BUILD_OAM, CX4_FULL, on_chip_end, NULL);
}

void mmx2_sprites_reset(void) {
  s_open = -1;
  memset(s_list, 0, sizeof(s_list));
  mmx_sprites_reset();
}

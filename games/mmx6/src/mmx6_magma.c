/* Ver mmx6_magma.h. */
#include "mmx6_magma.h"

#include "mmx6_ram.h"
#include "psx_scene.h"

#define STAGE_MAGMA 3u

static bool s_enabled;

void mmx6_magma_set_enabled(bool enabled) { s_enabled = enabled; }

/* --- objetos --------------------------------------------------------------------- */

#define OVERLAY_LOADED 0x80013E8Cu /* a carga da fase acabou de esperar o CD */
#define LIST_POINTER (X6_RECORD_LISTS + STAGE_MAGMA * 8u)
#define FIXED_POINTER (X6_FIXED_LISTS + STAGE_MAGMA * 8u)
#define OLD_LIST 0x800F3280u
#define OLD_COUNT 138u
#define OLD_FIXED 0x800F36D8u /* dois anéis e uma porta */
#define FIXED_DOOR (OLD_FIXED + 2u * X6_RECORD_SIZE)
/* O código desta fase acaba em 0x800F44A0, e o do chefe começa em 0x800FA000. */
#define NEW_LIST 0x800F9800u

enum { TYPE_VIRUS = 0x0F, TYPE_RING = 0x19, TYPE_DOOR = 0x08 /* na lista de cenário */ };

/* Cada registro: marcas, tipo, subtipo, espécie (0 a 2: inimigo, a partir de
 * qual dificuldade; 3: gatilho; 4: objeto de cenário), x e y. */
typedef struct Record {
  uint8_t type, sub, kind;
  uint16_t x, y;
} Record;

/* Os três anéis da lista que saem: os do poço, um por caminho, e o da travessia. */
static const uint8_t k_rings_out[][2] = {{24, 0x09}, {25, 0x08}, {26, 0x0A}};

/* As duas salas que tinham anel e nada mais. Os vírus infectam Reploids, e há
 * um em cada sala: estes só nascem quando o jogador já chegou a ele. Nenhum
 * nasce à vista do ponto de retorno da segunda. */
static const Record k_new[] = {
    {TYPE_VIRUS, 0, 0, 880, 600},
    {TYPE_VIRUS, 1, 2, 912, 560},
    {TYPE_VIRUS, 0, 0, 744, 2740},
    {TYPE_VIRUS, 1, 2, 704, 2600},
};
#define NEW_COUNT (sizeof(k_new) / sizeof(k_new[0]))

/* A fase em andamento é a refeita? A resposta está na RAM, e por isso vale
 * também depois de carregar um estado gravado. */
static bool rebuilt(const Psx *p) {
  return xps_u8(p, X6_STAGE) == STAGE_MAGMA && !xps_u8(p, X6_AREA) && xps_u32(p, LIST_POINTER) == NEW_LIST;
}

/* A fase é a que a reforma conhece? Não, se um mod mexeu nela. */
static bool known_stage(const Psx *p) {
  for (size_t i = 0; i < sizeof(k_rings_out) / sizeof(k_rings_out[0]); i++) {
    const uint32_t at = OLD_LIST + k_rings_out[i][0] * X6_RECORD_SIZE;
    if (xps_u8(p, at + 1) != TYPE_RING || xps_u8(p, at + 2) != k_rings_out[i][1]) return false;
  }
  return xps_u32(p, LIST_POINTER) == OLD_LIST && xps_u32(p, FIXED_POINTER) == OLD_FIXED &&
         xps_u8(p, OLD_LIST + OLD_COUNT * X6_RECORD_SIZE + 3) == X6_RECORD_END && xps_u8(p, OLD_FIXED + 1) == TYPE_RING &&
         xps_u8(p, OLD_FIXED + X6_RECORD_SIZE + 1) == TYPE_RING;
}

static uint32_t put_record(Psx *p, uint32_t at, const Record *r) {
  psx_wr8(p, at, 0, 0);
  psx_wr8(p, at + 1, r->type, 0);
  psx_wr8(p, at + 2, r->sub, 0);
  psx_wr8(p, at + 3, r->kind, 0);
  psx_wr16(p, at + 4, r->x, 0);
  psx_wr16(p, at + 6, r->y, 0);
  return at + X6_RECORD_SIZE;
}

/* Os ponteiros das listas ficam no executável, que não é relido: é preciso
 * devolver os originais quando a fase carrega sem a reforma. */
static void set_lists(Psx *p) {
  if (xps_u32(p, LIST_POINTER) == NEW_LIST) {
    psx_wr32(p, LIST_POINTER, OLD_LIST, 0);
    psx_wr32(p, FIXED_POINTER, OLD_FIXED, 0);
  }
  if (!s_enabled || !known_stage(p)) return;
  uint32_t to = NEW_LIST;
  for (uint32_t i = 0; i < OLD_COUNT; i++) {
    bool out = false;
    for (size_t k = 0; k < sizeof(k_rings_out) / sizeof(k_rings_out[0]); k++) out = out || k_rings_out[k][0] == i;
    if (out) continue;
    for (uint32_t w = 0; w < X6_RECORD_SIZE; w += 4) psx_wr32(p, to + w, xps_u32(p, OLD_LIST + i * X6_RECORD_SIZE + w), 0);
    to += X6_RECORD_SIZE;
  }
  for (size_t i = 0; i < NEW_COUNT; i++) to = put_record(p, to, &k_new[i]);
  psx_wr32(p, to, (uint32_t)X6_RECORD_END << 24, 0);
  psx_wr32(p, LIST_POINTER, NEW_LIST, 0);
  psx_wr32(p, FIXED_POINTER, FIXED_DOOR, 0);
}

static PsxBlockFn s_loaded;

static void on_loaded(Psx *p) {
  if (xps_u8(p, X6_STAGE) == STAGE_MAGMA && !xps_u8(p, X6_AREA)) set_lists(p);
  xps_original(p, s_loaded);
}

/* --- cenário --------------------------------------------------------------------- */

#define FN_RESET_MAP 0x80017E24u /* a cada começo e recomeço: refaz o cenário a partir da cópia */

/* A ilha da travessia, entre a primeira e a segunda plataforma e 48 pixels mais
 * alta: a metade esquerda de uma e a direita da outra. */
#define ISLAND_SCREEN 0x1Du
#define ISLAND_X 4u
#define ISLAND_Y 6u
#define ISLAND_W 6u
#define ISLAND_H 4u
static const uint16_t k_island[ISLAND_H][ISLAND_W] = {
    {0x0F3, 0x0A6, 0x002, 0x003, 0x004, 0x0A7},
    {0x0F4, 0x0CB, 0x005, 0x006, 0x007, 0x0CC},
    {0x086, 0x0F5, 0x0D2, 0x0F7, 0x0F8, 0x0D5},
    {0x086, 0x086, 0x663, 0x0DB, 0x086, 0x086},
};

static uint32_t island_at(const Psx *p, uint32_t x, uint32_t y) {
  return xps_u32(p, X6_MAP_COPY) + ISLAND_SCREEN * X6_SCREEN_SIZE + ((ISLAND_Y + y) * X6_SCREEN_BLOCKS + ISLAND_X + x) * 2u;
}

static void build_island(Psx *p) {
  /* só onde não há nada sólido: ou já foi feita, ou um mod mudou a fase */
  for (uint32_t y = 0; y < ISLAND_H; y++)
    for (uint32_t x = 0; x < ISLAND_W; x++)
      if (xps_u8(p, xps_u32(p, XPS_SP_TILE_ATTRS) + (xps_u16(p, island_at(p, x, y)) & 0x3FFFu) * 4u)) return;
  for (uint32_t y = 0; y < ISLAND_H; y++)
    for (uint32_t x = 0; x < ISLAND_W; x++) psx_wr16(p, island_at(p, x, y), k_island[y][x], 0);
}

static PsxBlockFn s_reset_map;

static void on_reset_map(Psx *p) {
  if (rebuilt(p)) build_island(p);
  xps_original(p, s_reset_map);
}

/* --- magma ----------------------------------------------------------------------- */

#define FN_MOVE_LAYER 0x800293CCu /* a cada quadro de jogo: a terceira camada segue a câmera */
#define LAYER (X6_LAYERS + 2u * XPS_LAYER_SIZE)
#define BACK_LAYER (X6_LAYERS + XPS_LAYER_SIZE)
#define LAYER_SHOWN 0x03u
#define LAYER_MODE 0x04u
#define LAYER_Y 0x0Eu
#define LAYER_OFFSET_X 0x40u
#define LAYER_OFFSET_Y 0x42u
#define LAYER_REDRAW 0x4Cu /* 1: refaz os blocos na tela */
/* Sem uso nesta camada: só a primeira tem limites. */
#define LAYER_HEIGHT 0x2Cu /* nosso: altura do magma no mapa; 0: desligado */
#define LAYER_TIDE 0x2Eu   /* nosso: quadros desde o começo da travessia */
enum { MODE_HALF = 1, MODE_FOLLOW = 2 }; /* metade da câmera; câmera mais o deslocamento */

/* No desenho da camada: quatro quadros de animação lado a lado, a superfície
 * nesta linha e nada visível desta outra até ela. */
#define ART_X 960
#define ART_PITCH 608
#define ART_FRAMES 4u
#define ART_TIME 10u
#define ART_SURFACE 1854
#define ART_CLEAR 1600

#define CAMERA_BOTTOM 0x28u /* na primeira camada: o mais baixo que a câmera vai */
#define CAMERA_TOP 0x2Au    /* e o mais alto */
#define CAMERA_LOW 0x2Eu /* na primeira camada: até onde o jogador desce na tela antes de ela descer */
#define VIEW_LOW 0x6B    /* o das lutas com anel: sobra tela embaixo para ver o magma */
#define VIEW_LOW_X 0xAB
#define VIEW_LOW_ZERO 0xAA

#define WELL_TOP 0x3B0 /* a câmera na saída do poço, e nas salas até a do chefe */
#define WELL_LEFT 2880
#define WELL_RIGHT 3184
#define CROSSING_END 0xEE0 /* a câmera chegou à sala antes do chefe */
#define MAGMA_LOW 1246     /* a altura do original na travessia; é onde a subida para */
#define MAGMA_HIGH 1168    /* a maré cobre as três plataformas e não chega à ilha */
#define START_BELOW 24     /* abaixo da tela mais baixa do poço, quando a porta fecha */
#define PLAYER_FEET 21
#define TOUCH 16 /* do centro do jogador até onde o magma mata */

/* A subida: a do original (1 pixel a cada 4 quadros) perto do jogador, o dobro
 * mais longe, e sem ficar para trás de quem sobe depressa. No ar a conta tem a
 * altura de um pulo a mais: pular não chama o magma, subir pela parede sim. */
#define NEAR 64
#define FAR 104
#define JUMP 64

#define TIDE_LOW 396u  /* quadros até começar a subir */
#define TIDE_CYCLE 612u

#define PLAYER_TOUCHING 0x89u
#define PLAYER_HP 0x5Cu
#define PLAYER_HELD_STILL 0xD0u /* o jogo está com o controle do personagem */
#define HP_KILLED 0x80u
#define ON_FLOOR 8u

#define FN_SOUND 0x80016C48u /* a0: banco; a1: som; a2: quem o faz, ou 0 */
#define BANK_STAGE 5u
#define SOUND_MAGMA 1u

static PsxBlockFn s_move_layer;

static void roar(Psx *p) {
  const uint32_t a0 = p->r[4], back = p->r[31];
  p->r[4] = BANK_STAGE;
  p->r[5] = SOUND_MAGMA;
  p->r[6] = 0;
  xps_call(p, FN_SOUND, NULL, FN_MOVE_LAYER);
  p->r[4] = a0;
  p->r[31] = back;
}

static void set_view_low(Psx *p, int value) { psx_wr16(p, X6_LAYERS + CAMERA_LOW, (uint32_t)value, 0); }

static void magma_off(Psx *p) {
  psx_wr16(p, LAYER + LAYER_HEIGHT, 0, 0);
  psx_wr16(p, LAYER + LAYER_TIDE, 0, 0);
  psx_wr16(p, LAYER + LAYER_OFFSET_X, 0, 0);
  psx_wr16(p, LAYER + LAYER_OFFSET_Y, 0, 0);
  psx_wr8(p, LAYER + LAYER_MODE, MODE_HALF, 0);
  psx_wr8(p, LAYER + LAYER_REDRAW, 1, 0);
  set_view_low(p, xps_u8(p, X6_PLAYER + 2) ? VIEW_LOW_ZERO : VIEW_LOW_X);
}

/* Quantos pixels o magma sobe no poço neste quadro. */
static int climb(const Psx *p, int height, int feet, uint32_t frame) {
  const int gap = height - feet;
  const bool floor = (xps_u8(p, X6_PLAYER + PLAYER_TOUCHING) & ON_FLOOR) != 0;
  if (gap > (floor ? FAR : FAR + JUMP)) return 2;
  return frame % (gap > NEAR ? 2u : 4u) == 0;
}

/* As portas depois de cada anel só abrem com ele vencido; sem ele, a marca fica
 * ligada. A da primeira sala, ao abrir, cria o anel da segunda. */
#define RING_BEATEN (X6_ENGINE + 0x26u)
#define RINGS_FROM 1296 /* depois da porta da segunda sala: a bifurcação, que ainda tem anel */
#define ROOM_RING 4u

static void open_doors(Psx *p) {
  const int x = xps_s16(p, X6_PLAYER + X6_PLAYER_X);
  if (x >= RINGS_FROM && x < WELL_LEFT) return;
  if (!xps_u8(p, RING_BEATEN)) psx_wr8(p, RING_BEATEN, 1, 0);
  if (x >= WELL_LEFT) return;
  for (uint32_t i = 0; i < X6_ENEMY_COUNT; i++) {
    const uint32_t at = X6_ENEMIES + i * X6_ENEMY_SIZE;
    if (xps_u8(p, at) && xps_u8(p, at + 1) == TYPE_RING && xps_u8(p, at + 2) == ROOM_RING) psx_wr8(p, at, 0, 0);
  }
}

/* Um golpe no vão da porta joga o jogador contra ela, e ele morre esmagado. No
 * original não havia quem o acertasse ali: o anel já tinha morrido, ou o outro
 * segurava o jogador até a porta fechar. */
#define DOOR_STEP 5u      /* 0: parada; daí em diante abre, deixa passar e fecha */
#define DOOR_SAFE 4u      /* quadros sem levar golpe, renovados enquanto ela se mexe */
#define PLAYER_SAFE 0x61u /* quadros que faltam para poder levar outro golpe */

static void guard_doorway(Psx *p) {
  if (xps_u8(p, X6_PLAYER + PLAYER_SAFE) >= DOOR_SAFE) return;
  for (uint32_t i = 0; i < X6_SCENERY_COUNT; i++) {
    const uint32_t at = X6_SCENERY + i * X6_SCENERY_SIZE;
    if (!xps_u8(p, at) || xps_u8(p, at + 1) != TYPE_DOOR || !xps_u8(p, at + DOOR_STEP)) continue;
    psx_wr8(p, X6_PLAYER + PLAYER_SAFE, DOOR_SAFE, 0);
    return;
  }
}

static void run_magma(Psx *p) {
  const int x = xps_s16(p, X6_PLAYER + X6_PLAYER_X), y = xps_s16(p, X6_PLAYER + X6_PLAYER_Y);
  const int camera_x = xps_s16(p, X6_LAYERS + 0xA), camera_y = xps_s16(p, X6_LAYERS + 0xE);
  const uint32_t frame = xps_u32(p, X6_FRAME_COUNTER);
  const bool well = x >= WELL_LEFT && x < WELL_RIGHT;
  int height = xps_u16(p, LAYER + LAYER_HEIGHT);
  if (x < WELL_LEFT || camera_x >= CROSSING_END) {
    if (height) magma_off(p);
    /* O fundo da sala do chefe é da segunda camada, que fica na altura em que
     * estava: a de quem recomeça na sala anterior. */
    if (height && camera_x >= CROSSING_END) psx_wr16(p, BACK_LAYER + LAYER_Y, WELL_TOP, 0);
    return;
  }
  const int was = height;
  /* A porta prende a câmera na entrada; no original, quem a soltava era o anel
   * vencido. */
  if (well && !xps_u8(p, X6_PLAYER + PLAYER_HELD_STILL)) psx_wr16(p, X6_LAYERS + CAMERA_TOP, WELL_TOP, 0);
  if (!height) {
    height = well ? xps_s16(p, X6_LAYERS + CAMERA_BOTTOM) + PSX_SCREEN_H + START_BELOW : MAGMA_LOW;
    set_view_low(p, VIEW_LOW);
    psx_wr8(p, LAYER + LAYER_MODE, MODE_FOLLOW, 0);
    if (well) roar(p);
  } else if (!xps_u8(p, X6_PLAYER + PLAYER_HELD_STILL)) {
    if (well) {
      height -= climb(p, height, y + PLAYER_FEET, frame);
      if (height < MAGMA_LOW) height = MAGMA_LOW;
    } else {
      const uint32_t tide = xps_u16(p, LAYER + LAYER_TIDE);
      const int target = tide < TIDE_LOW ? MAGMA_LOW : MAGMA_HIGH;
      if (tide == TIDE_LOW) roar(p);
      if (frame % 2u == 0) height += (target > height) - (target < height);
      psx_wr16(p, LAYER + LAYER_TIDE, (tide + 1u) % TIDE_CYCLE, 0);
    }
    const uint8_t hp = xps_u8(p, X6_PLAYER + PLAYER_HP);
    if (y + TOUCH >= height && hp && !(hp & HP_KILLED)) psx_wr8(p, X6_PLAYER + PLAYER_HP, HP_KILLED, 0);
  }
  if (height != was) psx_wr16(p, LAYER + LAYER_HEIGHT, (uint32_t)height, 0);
  /* Na travessia, a segunda camada tem um magma parado, que o anel escondia:
   * ele é desenhado nela. Fica apagada dali em diante, como quando ele morre. */
  if (!well) psx_wr8(p, BACK_LAYER + LAYER_SHOWN, 0, 0);

  const int origin = camera_x < 0xC00 ? 0xB20 : 0xCA0;
  const int offset_x = ART_X + (int)(frame / ART_TIME % ART_FRAMES) * ART_PITCH - origin;
  int offset_y = ART_SURFACE - height;
  if (camera_y + offset_y < ART_CLEAR) offset_y = ART_CLEAR - camera_y;
  if (offset_x != xps_s16(p, LAYER + LAYER_OFFSET_X) || !was) psx_wr8(p, LAYER + LAYER_REDRAW, 1, 0);
  psx_wr16(p, LAYER + LAYER_OFFSET_X, (uint32_t)offset_x & 0xFFFFu, 0);
  psx_wr16(p, LAYER + LAYER_OFFSET_Y, (uint32_t)offset_y & 0xFFFFu, 0);
}

static void on_move_layer(Psx *p) {
  if (xps_u8(p, X6_ENGINE) == X6_PLAYING && rebuilt(p)) {
    open_doors(p);
    guard_doorway(p);
    run_magma(p);
  }
  xps_original(p, s_move_layer);
}

void mmx6_magma_install(PsxBlockFn *table) {
  xps_hook(table, OVERLAY_LOADED, on_loaded, &s_loaded);
  xps_hook(table, FN_RESET_MAP, on_reset_map, &s_reset_map);
  xps_hook(table, FN_MOVE_LAYER, on_move_layer, &s_move_layer);
}

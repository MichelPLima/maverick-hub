/* Aprimoramentos visuais do X1 (brilho, aura da carga, rastro do dash): ver
 * mmx1_glow.h e docs/context/mmx1-brilho.md. */
#include "mmx1_glow.h"
#include "mmx1_scenery.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ppu_wide.h"
#include "snes_frame.h"
#include "snes_hooks.h"
#include "video/video.h"

/* Desenho dos sprites de um objeto: $80D6A7 com X = endereço do objeto (D =
 * 0). Cada peça vai para a entrada $E4 & $7F do OAM sombra ($0700, 4 bytes:
 * x, y, tile, atributos), e $E4 anda uma por peça (peça fora da tela não
 * conta). Sai pelo RTS em $80D764 ou, com o OAM cheio, por $80D765. */
#define HOOK_DRAW_OBJECT 0x80D6A7
#define HOOK_DRAW_END 0x80D764
#define HOOK_DRAW_FULL 0x80D765
#define RAM_OAM_NEXT 0x00E4
#define RAM_SHADOW_OAM 0x0700

/* Objetos (todos com +0 vivo, +5 x e +8 y no mapa, 16 bits, e +$0A tipo). */
#define PLAYER_OBJ 0x0BA8   /* o X: cabeça; o resto do corpo em $0C38, $0C58 e $0C78 */
#define PLAYER_STATE 0x02   /* 4 andando, 6 no ar, $0E parede, $14 dash */
#define PLAYER_SPEED 0x1C   /* velocidade x, 16 bits com sinal: $178 andando, $375 no dash */
#define STATE_DASH 0x14
#define DASH_SPEED 0x300
/* Montado na Ride Armor: o X fica com +2 = $2C e a mesma posição (+5, +8) do
 * objeto da armadura (visto em $0E18 na fase do Chill Penguin, entre a carga
 * e os tiros). A velocidade do X fica parada no valor de antes de subir; o
 * dash é o da armadura: +2 = $0E e velocidade x em +$1A ($178 andando, $400
 * no dash). Ver docs/context/mmx1-brilho.md, "Rastro do dash". */
#define STATE_RIDE 0x2C
#define RIDE_STATE_DASH 0x0E
#define RIDE_SPEED 0x1A
#define RIDE_FIRST (CHARGE_OBJ + 1)
#define RIDE_END SHOT_FIRST
#define CHARGE_OBJ 0x0C98   /* faíscas da carga do buster (só durante a carga) */
#define SHOT_FIRST 0x1228   /* tiros do X: 8 x $40 */
#define SHOT_END 0x1428
#define ESHOT_FIRST 0x1428  /* tiros dos inimigos: 8 x $40 */
#define ESHOT_END 0x1628
#define ITEM_FIRST 0x1628   /* itens e outros (fila 0): 16 x $30 */
#define ITEM_END 0x1928
#define FX_FIRST 0x1928     /* efeitos, veículos do cenário: 31 x $20 */
#define FX_END 0x1D08
#define OBJ_ALIVE 0x00
#define OBJ_X 0x05
#define OBJ_Y 0x08
#define OBJ_TYPE 0x0A
/* Câmera que $80D6A7 desconta da posição do objeto. */
#define RAM_CAM_X 0x1E4D
#define RAM_CAM_Y 0x1E50

/* O jogo desenha alguns tiros só em quadros alternados: o Storm Tornado (tipo
 * 11) se inscreve na lista de desenho só com o contador $0B9C par ($83:95C9).
 * Num quadro em que um tiro vivo, desenhado no anterior, fica sem sprite, o
 * brilho usa os pixels dele do quadro anterior, andados o quanto o objeto
 * andou na tela ("fantasma"). A imagem do jogo continua igual. */

/* Só durante a fase (fora dela as filas podem ter outros objetos) e sem a
 * tela de pausa por cima (docs/context/mmx1-widescreen.md). */
#define RAM_MODE 0x00D1    /* 2 da seleção de fases em diante, 128 demonstração */
#define RAM_SUBMODE 0x00D2 /* com $D1 = 2: 4 jogando */
#define RAM_MENU 0x1F24    /* não zero: tela de pausa */

#define MAX_OBJS 32      /* objetos acompanhados num quadro */
#define MAX_LIGHTS 32
#define TRAIL_POINTS 7   /* posições guardadas por luz (a atual e 6 antes) */
#define TRAIL_JUMP 48.0f /* mais que isso entre dois quadros: outro objeto na mesma vaga */
#define IMG_PIXELS (PPU_WIDE_MAX_WIDTH * 239)

/* Rastro do dash: o X de alguns quadros atrás, parado no mapa. */
#define STAMPS 16
#define STAMP_MAX 96 /* o X na Ride Armor passa de 64 de altura com o soco */
#define AFTER_STEP 6    /* quadros entre duas imagens do rastro */
#define AFTER_COUNT 3

const char *const mmx1_glow_values[] = {"off", "soft", "normal", "strong", NULL};
const char *const mmx1_glow_labels[] = {"Desligado", "Suave", "Normal", "Forte", NULL};
static const float k_strength[] = {0.0f, 0.6f, 1.0f, 1.6f};

enum { CAT_NONE, CAT_XSHOT, CAT_CHARGE, CAT_ESHOT, CAT_ITEM, CAT_FX, CAT_PLAYER };

typedef struct Light {
  uint16_t obj;
  uint8_t cat;
  bool glow;      /* brilha (halo e rastro); se não, só ilumina o cenário */
  int count;      /* pixels na imagem */
  bool ghost;     /* sem sprite neste quadro: pixels do anterior, andados */
  int dx, dy;     /* fantasma: o quanto andou desde o quadro desenhado */
  uint8_t type;   /* +$0A */
  int ax, ay;     /* posição na tela pela RAM */
  int bx0, by0, bx1, by1; /* caixa dos pixels, na imagem */
  float r, g, b;  /* cor da luz, o canal maior em 1 */
  float power;    /* 0 a 1, pelo tamanho na tela */
  int npts;
  float px[TRAIL_POINTS], py[TRAIL_POINTS]; /* [0] = agora, em pixels da imagem */
} Light;

typedef struct Frame {
  int n;
  Light lights[MAX_LIGHTS];
  uint8_t *ent;    /* mapa da PPU: entrada do OAM + 1 do sprite acompanhado */
  uint8_t *mask;   /* o que brilha (255) */
  uint32_t *img;   /* a imagem deste quadro (cópia, fonte dos fantasmas) */
  uint32_t *color; /* cores no lugar das do jogo (A = 255), o resto 0 */
  bool has_color;
  uint16_t obj[128]; /* dono acompanhado de cada entrada do OAM (0 = nenhum) */
  uint8_t cat[128];  /* e a categoria dele */
  bool world[128];   /* a entrada é de um objeto do jogo (não da HUD) */
  uint16_t owner[128]; /* objeto que desenhou a entrada (qualquer um; 0 = HUD) */
  uint8_t *layers;   /* mapa das camadas (luz no cenário) */
  uint8_t *colors;   /* índice da CGRAM de cada pixel */
  uint8_t *emit;     /* quanto cada pixel do cenário ilumina em volta */
  bool has_emit;
  bool scenery;      /* a fase tem cenário que brilha (tabelas abaixo) */
  uint8_t sc_glow[5][256], sc_emit[5][256];
  bool depth;        /* profundidade neste quadro (jogando) */
  bool has_player;   /* o X na imagem, jogando (sombra) */
  float pcx, pcy;    /* centro dos pixels dele */
  int pbx0, pby0, pbx1, pby1; /* caixa deles */
  float haze[3];     /* cor da névoa: média do fundo distante, suavizada */
  uint32_t aura;     /* cor da aura neste quadro (0 = sem aura) */
  long tick;
  int camx, camy;
  int w, h;
} Frame;

static int s_level;      /* brilho dos tiros do X */
static bool s_world;     /* brilho dos inimigos, explosões e itens */
static bool s_aura;      /* aura da carga */
static bool s_trail;     /* rastro do dash */
static bool s_light;     /* luz no cenário */
static bool s_scenery;   /* cenário que brilha */
static bool s_depth;     /* profundidade no fundo distante */
static bool s_shadow;    /* sombra do X pela luz dos tiros */
static bool s_on;        /* alguma das sete */
static float s_haze[3];  /* média do fundo distante, de quadro em quadro */
static bool s_haze_valid;
static long s_tick;

/* Dono de cada entrada do OAM no último desenho dos objetos e o conteúdo
 * dela naquele momento (x | y << 8 | tile << 16 | atributos << 24), para
 * conferir com o OAM que a PPU recebeu. Duas gerações: o jogo pode desenhar
 * o quadro seguinte ainda dentro do vblank (sempre, com "Sem lentidão"), e
 * vale a que bate com o OAM da PPU (o mesmo em mmx1_motion.c). */
static uint16_t s_owner[128], s_prev_owner[128];
static uint8_t s_owner_cat[128], s_prev_cat[128];
static uint32_t s_sig[128], s_prev_sig[128];
static uint16_t s_draw_obj;
static uint16_t s_ride_obj; /* armadura em que o X está montado (0 = nenhuma) */
static int s_draw_start = -1;

/* Entradas conferidas do quadro em desenho. */
static uint16_t s_ent_obj[128];
static uint8_t s_ent_cat[128];
static bool s_ent_world[128];
static uint16_t s_ent_owner[128];

static Frame s_frames[2];
static int s_cur; /* s_frames[s_cur] = último quadro; o outro, o anterior */
static uint8_t s_ent_buf[2][IMG_PIXELS];
static uint8_t s_mask_buf[2][IMG_PIXELS];
static uint32_t s_img_buf[2][IMG_PIXELS];
static uint32_t s_color_buf[2][IMG_PIXELS];
static uint8_t s_layer_buf[2][IMG_PIXELS];
static uint8_t s_colors_buf[2][IMG_PIXELS];
static uint8_t s_emit_buf[2][IMG_PIXELS];
static uint8_t s_mid_emit[IMG_PIXELS];
/* Imagem do meio do 120 fps: máscara e cores montadas aqui. */
static uint8_t s_mid_mask[IMG_PIXELS];
static uint32_t s_mid_color[IMG_PIXELS];
static bool s_mid_dirty;
/* Imagem com o rastro do dash (cópia da do jogo). */
static uint32_t s_trail_img[IMG_PIXELS];

/* Cor da carga (das faíscas) e quando foi vista. */
static float s_charge_r, s_charge_g, s_charge_b;
static long s_charge_tick = -1000;

typedef struct Stamp {
  long tick; /* 0 = vaga livre */
  int wx, wy; /* canto no mapa */
  int w, h;
  uint32_t pix[STAMP_MAX * STAMP_MAX]; /* A = 0: transparente */
} Stamp;
static Stamp s_stamps[STAMPS];
static int s_stamp_next;

/* ---- objetos ------------------------------------------------------------- */

static uint16_t ram16(const uint8_t *ram, int a) { return (uint16_t)(ram[a] | ram[a + 1] << 8); }

static bool playing(const uint8_t *ram) {
  return ram && ((ram[RAM_MODE] == 2 && ram[RAM_SUBMODE] == 4) || ram[RAM_MODE] == 128) && !ram[RAM_MENU];
}

/* Teste: MMX_GLOW_OBJS="1428-1628,1928-1D08:02" faz brilhar (como tiro do X)
 * só os objetos dessas faixas, com o tipo +$0A dado ou qualquer um. */
static int s_dbg_n = -1;
static uint16_t s_dbg[16][3];
static bool debug_ranges(uint16_t obj, const uint8_t *ram, bool *hit) {
  if (s_dbg_n < 0) {
    s_dbg_n = 0;
    const char *e = getenv("MMX_GLOW_OBJS");
    unsigned a, b, t;
    int used;
    while (e && s_dbg_n < 16 && sscanf(e, "%x-%x%n", &a, &b, &used) == 2) {
      s_dbg[s_dbg_n][0] = (uint16_t)a;
      s_dbg[s_dbg_n][1] = (uint16_t)b;
      s_dbg[s_dbg_n][2] = 0x100;
      e += used;
      if (*e == ':' && sscanf(e + 1, "%x%n", &t, &used) == 1) {
        s_dbg[s_dbg_n][2] = (uint16_t)t;
        e += 1 + used;
      }
      s_dbg_n++;
      if (*e == ',') e++;
    }
  }
  if (!s_dbg_n) return false;
  *hit = false;
  for (int i = 0; i < s_dbg_n; i++)
    if (obj >= s_dbg[i][0] && obj < s_dbg[i][1] && (s_dbg[i][2] == 0x100 || ram[obj + OBJ_TYPE] == s_dbg[i][2]))
      *hit = true;
  return true;
}

/* O que é o objeto. Tipos (+$0A) vistos nas oito fases e na introdução (ver
 * docs/context/mmx1-brilho.md, "Objetos"): nos tiros dos inimigos ficam de
 * fora os objetos físicos; nas outras duas filas só entram os da lista. */
static int category(uint16_t obj, const uint8_t *ram) {
  bool hit;
  if (debug_ranges(obj, ram, &hit)) return hit ? CAT_XSHOT : CAT_NONE;
  if (obj == PLAYER_OBJ || obj == 0x0C38 || obj == 0x0C58 || obj == 0x0C78) return CAT_PLAYER;
  /* A Ride Armor com o X dentro conta como parte do X (aura e rastro). */
  if (obj >= RIDE_FIRST && obj < RIDE_END && ram[PLAYER_OBJ + PLAYER_STATE] == STATE_RIDE &&
      ram16(ram, obj + OBJ_X) == ram16(ram, PLAYER_OBJ + OBJ_X) &&
      ram16(ram, obj + OBJ_Y) == ram16(ram, PLAYER_OBJ + OBJ_Y)) {
    s_ride_obj = obj;
    return CAT_PLAYER;
  }
  if (obj == CHARGE_OBJ) return CAT_CHARGE;
  if (obj >= SHOT_FIRST && obj < SHOT_END) return CAT_XSHOT;
  uint8_t t = ram[obj + OBJ_TYPE];
  if (obj >= ESHOT_FIRST && obj < ESHOT_END && (obj - ESHOT_FIRST) % 0x40 == 0)
    return t == 0x08 || t == 0x22 || t == 0x25 ? CAT_NONE : CAT_ESHOT; /* barril, pedra, paraquedas */
  if (obj >= ITEM_FIRST && obj < ITEM_END && (obj - ITEM_FIRST) % 0x30 == 0)
    return t == 0x01 || t == 0x05 || t == 0x0B ? CAT_ITEM : CAT_NONE; /* cápsula, sub-tanque, coração */
  if (obj >= FX_FIRST && obj < FX_END && (obj - FX_FIRST) % 0x20 == 0)
    return t == 0x01 || t == 0x02 || t == 0x0B ? CAT_FX : CAT_NONE; /* faísca, explosão, estouro */
  return CAT_NONE;
}

/* É uma luz: ilumina o cenário (com a luz no cenário ligada) e projeta a
 * sombra do X (com a sombra ligada). */
static bool emits(int cat) {
  return (s_light || s_shadow) && (cat == CAT_XSHOT || cat == CAT_CHARGE || cat == CAT_ESHOT || cat == CAT_FX);
}

/* Acompanhada: os pixels dela vão para o mapa da PPU. */
static bool tracked(int cat) {
  if (emits(cat)) return true;
  switch (cat) {
  case CAT_XSHOT: return s_level > 0;
  case CAT_CHARGE: return s_level > 0 || s_aura;
  case CAT_ESHOT:
  case CAT_ITEM:
  case CAT_FX: return s_world;
  case CAT_PLAYER: return s_aura || s_trail || s_shadow;
  default: return false;
  }
}

/* Brilha com a própria cor. */
static bool glowing(int cat) {
  switch (cat) {
  case CAT_XSHOT:
  case CAT_CHARGE: return s_level > 0;
  case CAT_ESHOT:
  case CAT_ITEM:
  case CAT_FX: return s_world;
  default: return false;
  }
}

/* Posição do objeto na tela, como $80D6A7 a calcula (sem os deslocamentos das
 * peças): só a diferença entre dois quadros é usada. */
static void obj_anchor(const uint8_t *ram, uint16_t obj, int *x, int *y) {
  *x = (int16_t)(ram16(ram, obj + OBJ_X) - ram16(ram, RAM_CAM_X));
  *y = (int16_t)(ram16(ram, obj + OBJ_Y) - ram16(ram, RAM_CAM_Y));
}

/* ---- ganchos (só leem) ---------------------------------------------------- */

static bool on_draw_object(SnesHookCpu *c, void *u) {
  (void)u;
  if (!s_on) return false;
  const uint8_t *ram = snes_frame_wram();
  s_draw_obj = snes_hook_x(c);
  s_draw_start = ram[RAM_OAM_NEXT] & 0x7F;
  static int log = -1;
  if (log < 0) log = getenv("MMX_GLOW_LOG") != NULL;
  if (log) fprintf(stderr, "glowlog %04X %02X %02X\n", s_draw_obj, ram[s_draw_obj + OBJ_TYPE], ram[s_draw_obj + 0x0B]);
  return false;
}

static bool on_draw_end(SnesHookCpu *c, void *u) {
  (void)c;
  (void)u;
  if (!s_on || s_draw_start < 0) return false;
  const uint8_t *ram = snes_frame_wram();
  int end = ram[RAM_OAM_NEXT] & 0x7F;
  if (end < s_draw_start) end = 128; /* deu a volta: até o fim do OAM */
  int cat = category(s_draw_obj, ram);
  if (!tracked(cat)) cat = CAT_NONE;
  for (int i = s_draw_start; i < end; i++) {
    const uint8_t *e = ram + RAM_SHADOW_OAM + i * 4;
    s_prev_owner[i] = s_owner[i];
    s_prev_cat[i] = s_owner_cat[i];
    s_prev_sig[i] = s_sig[i];
    s_owner[i] = s_draw_obj; /* todo objeto (a luz precisa saber o que não é HUD) */
    s_owner_cat[i] = (uint8_t)cat;
    s_sig[i] = (uint32_t)e[0] | (uint32_t)e[1] << 8 | (uint32_t)e[2] << 16 | (uint32_t)e[3] << 24;
  }
  s_draw_start = -1;
  return false;
}

/* Fim do vblank (o NMI já mandou o OAM sombra para a PPU): marca as entradas
 * dos objetos acompanhados. A entrada só vale se ainda é a que o objeto
 * desenhou (o jogo pode não ter refeito o OAM neste quadro). */
static void before_render(void *u) {
  (void)u;
  const uint16_t *oam = snes_frame_oam();
  const uint8_t *ram = snes_frame_wram();
  uint8_t mask[16] = {0};
  memset(s_ent_obj, 0, sizeof(s_ent_obj));
  memset(s_ent_cat, 0, sizeof(s_ent_cat));
  memset(s_ent_world, 0, sizeof(s_ent_world));
  memset(s_ent_owner, 0, sizeof(s_ent_owner));
  if (oam && playing(ram)) {
    for (int i = 0; i < 128; i++) {
      uint32_t sig = (uint32_t)oam[i * 2] | (uint32_t)oam[i * 2 + 1] << 16;
      bool cur = s_sig[i] == sig, prev = !cur && s_prev_sig[i] == sig;
      uint16_t obj = cur ? s_owner[i] : prev ? s_prev_owner[i] : 0;
      uint8_t cat = cur ? s_owner_cat[i] : prev ? s_prev_cat[i] : CAT_NONE;
      s_ent_world[i] = obj != 0;
      s_ent_owner[i] = obj;
      if (!obj || cat == CAT_NONE) continue;
      mask[i >> 3] |= (uint8_t)(1u << (i & 7));
      s_ent_obj[i] = obj;
      s_ent_cat[i] = cat;
    }
  }
  snes_frame_set_glow_sprites(mask);
}

/* ---- opções -------------------------------------------------------------- */

void mmx1_glow_init(void) {
  snes_hooks_add(HOOK_DRAW_OBJECT, on_draw_object, NULL);
  snes_hooks_add(HOOK_DRAW_END, on_draw_end, NULL);
  snes_hooks_add(HOOK_DRAW_FULL, on_draw_end, NULL);
  for (int i = 0; i < 2; i++) {
    s_frames[i].ent = s_ent_buf[i];
    s_frames[i].mask = s_mask_buf[i];
    s_frames[i].img = s_img_buf[i];
    s_frames[i].color = s_color_buf[i];
    s_frames[i].layers = s_layer_buf[i];
    s_frames[i].colors = s_colors_buf[i];
    s_frames[i].emit = s_emit_buf[i];
  }
}

void mmx1_glow_reset(void) {
  memset(s_owner, 0, sizeof(s_owner));
  memset(s_prev_owner, 0, sizeof(s_prev_owner));
  memset(s_sig, 0, sizeof(s_sig));
  memset(s_prev_sig, 0, sizeof(s_prev_sig));
  memset(s_ent_obj, 0, sizeof(s_ent_obj));
  memset(s_ent_cat, 0, sizeof(s_ent_cat));
  s_draw_start = -1;
  for (int i = 0; i < 2; i++) {
    s_frames[i].n = 0;
    s_frames[i].w = 0;
    s_frames[i].aura = 0;
    if (s_frames[i].has_color && s_frames[i].color) memset(s_frames[i].color, 0, sizeof(s_color_buf[0]));
    s_frames[i].has_color = false;
  }
  for (int i = 0; i < STAMPS; i++) s_stamps[i].tick = 0;
  s_charge_tick = -1000;
}

/* Liga ou desliga o conjunto (ganchos de render e mapa da PPU) e acerta a
 * força do brilho no vídeo. */
static void update_active(void) {
  bool on = s_level > 0 || s_world || s_aura || s_trail || s_light || s_scenery || s_depth || s_shadow;
  snes_frame_set_layers(s_light || s_scenery || s_depth || s_shadow);
  if (on != s_on) {
    mmx1_glow_reset();
    snes_frame_set_glow(on);
    snes_frame_set_glow_sprites(NULL);
    snes_frame_set_render_hooks(SNES_FRAME_HOOK_GLOW, on ? before_render : NULL, NULL, NULL);
  }
  s_on = on;
  /* Sem o brilho dos tiros, a aura e o brilho dos inimigos usam o Normal. */
  float k = s_level > 0 ? k_strength[s_level] : (s_world || s_aura || s_scenery) ? k_strength[2] : 0.0f;
  video_set_glow_strength(k);
}

void mmx1_glow_set(const char *name) {
  int level = 0;
  for (int i = 0; mmx1_glow_values[i]; i++)
    if (name && strcmp(name, mmx1_glow_values[i]) == 0) level = i;
  s_level = level;
  update_active();
}

void mmx1_glow_set_world(bool on) {
  s_world = on;
  update_active();
}

void mmx1_glow_set_aura(bool on) {
  s_aura = on;
  update_active();
}

void mmx1_glow_set_trail(bool on) {
  s_trail = on;
  update_active();
}

void mmx1_glow_set_light(bool on) {
  s_light = on;
  update_active();
}

void mmx1_glow_set_scenery(bool on) {
  s_scenery = on;
  update_active();
}

void mmx1_glow_set_depth(bool on) {
  s_depth = on;
  s_haze_valid = false;
  update_active();
}

void mmx1_glow_set_shadow(bool on) {
  s_shadow = on;
  update_active();
}

bool mmx1_glow_enabled(void) { return s_on; }

/* ---- por quadro ---------------------------------------------------------- */

static const Light *find_light(const Frame *f, uint16_t obj) {
  for (int i = 0; i < f->n; i++)
    if (f->lights[i].obj == obj) return &f->lights[i];
  return NULL;
}

static void wide_bars(int w, int *left, int *right) {
  *left = *right = 0;
  if (w > 256) snes_frame_wide_mask(left, right);
}

/* Máscara do que brilha a partir do mapa de entradas (cat: categoria de cada
 * entrada) e, com aura, os pixels do X pintados com a cor dela. Devolve se
 * pintou cores. */
static bool build_mask(const uint8_t *ent, const uint8_t *cat, uint32_t aura, int w, int h, uint8_t *mask,
                       uint32_t *color) {
  bool painted = false;
  bool glow_of[7];
  for (int c = 0; c < 7; c++) glow_of[c] = glowing(c);
  size_t n = (size_t)w * h;
  for (size_t p = 0; p < n; p++) {
    uint8_t e = ent[p];
    if (!e) {
      mask[p] = 0;
      continue;
    }
    int c = cat[e - 1];
    if (aura && c == CAT_PLAYER) {
      mask[p] = 255;
      color[p] = aura;
      painted = true;
    } else {
      mask[p] = glow_of[c] ? 255 : 0;
    }
  }
  return painted;
}

/* Cenário que brilha: soma à máscara do brilho as cores do catálogo e, com a
 * luz no cenário, monta a máscara do que ilumina em volta. Devolve se há
 * algo a iluminar. */
static bool scenery_mask(const Frame *f, const uint8_t *layers, const uint8_t *colors, int w, int h, uint8_t *mask,
                         uint8_t *emit) {
  bool any = false;
  size_t n = (size_t)w * h;
  for (size_t p = 0; p < n; p++) {
    uint8_t l = layers[p];
    if (l < 0x80) l &= 0x3F; /* sem o bit de prioridade */
    uint8_t g = 0, e = 0;
    if (l >= 1 && l <= 4) {
      g = f->sc_glow[l][colors[p]];
      e = f->sc_emit[l][colors[p]];
    }
    if (g > mask[p]) mask[p] = g;
    if (emit) {
      emit[p] = e;
      if (e) any = true;
    }
  }
  return any;
}

/* Pinta na máscara e nas cores de destino os pixels do objeto de L no quadro
 * src, andados (dx, dy). left/right: a tarja do widescreen. */
static void paint_ghost(const Frame *src, const Light *L, int dx, int dy, uint8_t *mask, uint32_t *color, int w,
                        int h, int left, int right) {
  for (int y = L->by0; y < L->by1; y++) {
    int ty = y + dy;
    if (ty < 0 || ty >= h) continue;
    for (int x = L->bx0; x < L->bx1; x++) {
      int tx = x + dx;
      uint8_t e = src->ent[(size_t)y * w + x];
      if (tx < left || tx >= w - right || !e || src->obj[e - 1] != L->obj) continue;
      mask[(size_t)ty * w + tx] = 255;
      color[(size_t)ty * w + tx] = src->img[(size_t)y * w + x] | 0xFF000000u;
    }
  }
}

/* Tiros do X desenhados no quadro anterior (não fantasmas), ainda vivos e do
 * mesmo tipo, sem sprite agora: brilham com os pixels de lá. */
static void add_ghosts(Frame *f, const Frame *prev, const uint8_t *ram) {
  if (prev->w != f->w || prev->h != f->h || s_level <= 0) return;
  int left, right;
  wide_bars(f->w, &left, &right);
  for (int i = 0; i < prev->n && f->n < MAX_LIGHTS; i++) {
    const Light *o = &prev->lights[i];
    if (o->ghost || o->obj < SHOT_FIRST || o->obj >= SHOT_END || find_light(f, o->obj)) continue;
    if (!ram[o->obj + OBJ_ALIVE] || ram[o->obj + OBJ_TYPE] != o->type) continue;
    int ax, ay;
    obj_anchor(ram, o->obj, &ax, &ay);
    int dx = ax - o->ax, dy = ay - o->ay;
    if (abs(dx) > TRAIL_JUMP || abs(dy) > TRAIL_JUMP) continue;
    paint_ghost(prev, o, dx, dy, f->mask, f->color, f->w, f->h, left, right);
    f->has_color = true;
    Light *L = &f->lights[f->n++];
    *L = *o;
    L->ghost = true;
    L->dx = dx;
    L->dy = dy;
    L->ax = ax;
    L->ay = ay;
    L->bx0 += dx;
    L->bx1 += dx;
    L->by0 += dy;
    L->by1 += dy;
    L->px[0] = o->px[0] + (float)dx;
    L->py[0] = o->py[0] + (float)dy;
    L->npts = 1;
    for (int k = 0; k < o->npts && L->npts < TRAIL_POINTS; k++) {
      L->px[L->npts] = o->px[k];
      L->py[L->npts] = o->py[k];
      L->npts++;
    }
  }
}

/* Acumulado dos pixels de um objeto na imagem. */
typedef struct Acc {
  uint16_t obj;
  int cat;
  double sr, sg, sb, sw, cx, cy;
  int count;
  int bx0, by0, bx1, by1;
} Acc;

static void light_color(const Acc *a, float *r, float *g, float *b) {
  float cr = (float)(a->sr / a->sw), cg = (float)(a->sg / a->sw), cb = (float)(a->sb / a->sw);
  float mean = (cr + cg + cb) / 3.0f;
  cr = fmaxf(0.0f, mean + (cr - mean) * 1.6f);
  cg = fmaxf(0.0f, mean + (cg - mean) * 1.6f);
  cb = fmaxf(0.0f, mean + (cb - mean) * 1.6f);
  float mx = fmaxf(1e-3f, fmaxf(cr, fmaxf(cg, cb)));
  *r = cr / mx;
  *g = cg / mx;
  *b = cb / mx;
}

/* O X no dash (ou no pulo com a velocidade do dash). */
static bool dashing(const uint8_t *ram) {
  if (ram[PLAYER_OBJ + PLAYER_STATE] == STATE_RIDE) {
    /* Montado: vale o dash da armadura (a velocidade do X fica parada). */
    uint16_t a = s_ride_obj;
    if (!a || !ram[a + OBJ_ALIVE]) return false;
    int16_t ride_speed = (int16_t)ram16(ram, a + RIDE_SPEED);
    return ram[a + PLAYER_STATE] == RIDE_STATE_DASH || abs(ride_speed) >= DASH_SPEED;
  }
  s_ride_obj = 0;
  int16_t speed = (int16_t)ram16(ram, PLAYER_OBJ + PLAYER_SPEED);
  return ram[PLAYER_OBJ + PLAYER_STATE] == STATE_DASH || abs(speed) >= DASH_SPEED;
}

/* Guarda os pixels do X deste quadro, com o canto no mapa. */
static void push_stamp(const Frame *f, const Acc *x) {
  int w = x->bx1 - x->bx0, h = x->by1 - x->by0;
  if (w <= 0 || h <= 0 || w > STAMP_MAX || h > STAMP_MAX) return;
  Stamp *s = &s_stamps[s_stamp_next];
  s_stamp_next = (s_stamp_next + 1) % STAMPS;
  int extra = (f->w - 256) / 2;
  s->tick = f->tick;
  s->wx = x->bx0 - extra + f->camx;
  s->wy = x->by0 + f->camy;
  s->w = w;
  s->h = h;
  for (int y = 0; y < h; y++)
    for (int xx = 0; xx < w; xx++) {
      size_t p = (size_t)(x->by0 + y) * f->w + x->bx0 + xx;
      uint8_t e = f->ent[p];
      s->pix[y * STAMP_MAX + xx] = e && f->cat[e - 1] == CAT_PLAYER ? f->img[p] | 0xFF000000u : 0;
    }
}

/* Profundidade: no X1 o fundo distante (paralaxe) é o BG2 sem o bit de
 * prioridade em todas as fases olhadas; o BG2 com prioridade não aparece, e
 * o chão da frente do Launch Octopus é BG3 (docs/context/mmx1-brilho.md,
 * "Profundidade"). */
#define DEPTH_CODE 2

/* Cor da névoa: a média do fundo distante na imagem, puxada aos poucos (uns
 * 7 quadros) para não piscar quando a cena troca. Com pouco fundo na tela,
 * fica a anterior. */
static void depth_haze(Frame *f, const uint32_t *img, int w, int h) {
  double r = 0, g = 0, b = 0;
  long n = 0;
  size_t total = (size_t)w * h;
  for (size_t p = 0; p < total; p++) {
    if (f->layers[p] != DEPTH_CODE) continue;
    uint32_t c = img[p];
    r += c & 0xFF;
    g += (c >> 8) & 0xFF;
    b += (c >> 16) & 0xFF;
    n++;
  }
  if (n * 50 >= (long)total) {
    float m[3] = {(float)(r / n / 255.0), (float)(g / n / 255.0), (float)(b / n / 255.0)};
    for (int i = 0; i < 3; i++) s_haze[i] = s_haze_valid ? s_haze[i] + (m[i] - s_haze[i]) * 0.15f : m[i];
    s_haze_valid = true;
  }
  if (!s_haze_valid) f->depth = false;
  memcpy(f->haze, s_haze, sizeof(f->haze));
}

void mmx1_glow_after_frame(void) {
  const Frame *prev = &s_frames[s_cur];
  s_cur ^= 1;
  Frame *f = &s_frames[s_cur];
  f->n = 0;
  f->w = 0;
  f->aura = 0;
  f->depth = false;
  if (f->has_color) memset(f->color, 0, sizeof(s_color_buf[0]));
  f->has_color = false;
  s_tick++;
  if (!s_on) return;
  int w, h;
  const uint32_t *img = snes_frame_image(&w, &h);
  const uint8_t *map = snes_frame_glow();
  const uint8_t *ram = snes_frame_wram();
  if (!img || !map || !ram) return;
  memcpy(f->ent, map, (size_t)w * h);
  memcpy(f->img, img, (size_t)w * h * 4);
  memcpy(f->obj, s_ent_obj, sizeof(f->obj));
  memcpy(f->cat, s_ent_cat, sizeof(f->cat));
  memcpy(f->world, s_ent_world, sizeof(f->world));
  memcpy(f->owner, s_ent_owner, sizeof(f->owner));
  bool maps = s_light || s_scenery || s_depth || s_shadow;
  const uint8_t *layers = maps ? snes_frame_layers() : NULL;
  const uint8_t *colors = maps ? snes_frame_colors() : NULL;
  if (layers) memcpy(f->layers, layers, (size_t)w * h);
  if (colors) memcpy(f->colors, colors, (size_t)w * h);
  f->scenery = s_scenery && layers && colors && mmx1_scenery_tables(ram, f->sc_glow, f->sc_emit);
  f->has_emit = false;
  f->w = w;
  f->h = h;
  f->tick = s_tick;
  f->camx = (int16_t)ram16(ram, RAM_CAM_X);
  f->camy = (int16_t)ram16(ram, RAM_CAM_Y);
  bool play = playing(ram);
  f->depth = s_depth && play && layers;
  if (f->depth) depth_haze(f, img, w, h);

  /* Um passe pela imagem: cor, centro e caixa de cada objeto acompanhado.
   * Cor: média dos pixels, pesando os claros e saturados (o miolo branco do
   * tiro não decide a cor da luz). */
  static Acc acc[MAX_OBJS];
  int nacc = 0;
  int8_t slot[128];
  for (int i = 0; i < 128; i++) {
    slot[i] = -1;
    if (!f->obj[i]) continue;
    /* As partes do X contam como um objeto só. */
    uint16_t key = f->cat[i] == CAT_PLAYER ? PLAYER_OBJ : f->obj[i];
    int k = 0;
    while (k < nacc && acc[k].obj != key) k++;
    if (k == nacc) {
      if (nacc == MAX_OBJS) continue;
      memset(&acc[k], 0, sizeof(acc[k]));
      acc[k].obj = key;
      acc[k].cat = f->cat[i];
      acc[k].bx0 = w;
      acc[k].by0 = h;
      nacc++;
    }
    slot[i] = (int8_t)k;
  }
  if (nacc) {
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++) {
        uint8_t e = f->ent[(size_t)y * w + x];
        if (!e || slot[e - 1] < 0) continue;
        Acc *a = &acc[slot[e - 1]];
        uint32_t p = img[(size_t)y * w + x];
        float r = (float)(p & 0xFF) / 255.0f, g = (float)((p >> 8) & 0xFF) / 255.0f,
              b = (float)((p >> 16) & 0xFF) / 255.0f;
        float lum = r * 0.3f + g * 0.59f + b * 0.11f;
        float mx = fmaxf(r, fmaxf(g, b)), mn = fminf(r, fminf(g, b));
        float wt = lum * (0.12f + mx - mn) * (0.12f + mx - mn) + 1e-4f;
        a->sr += r * wt;
        a->sg += g * wt;
        a->sb += b * wt;
        a->sw += wt;
        a->cx += x + 0.5;
        a->cy += y + 0.5;
        a->count++;
        if (x < a->bx0) a->bx0 = x;
        if (y < a->by0) a->by0 = y;
        if (x + 1 > a->bx1) a->bx1 = x + 1;
        if (y + 1 > a->by1) a->by1 = y + 1;
      }
  }

  const Acc *player = NULL;
  for (int k = 0; k < nacc; k++) {
    const Acc *a = &acc[k];
    if (a->count < 2) continue;
    if (a->cat == CAT_PLAYER) {
      player = a;
      continue;
    }
    if (a->cat == CAT_CHARGE) {
      light_color(a, &s_charge_r, &s_charge_g, &s_charge_b);
      s_charge_tick = s_tick;
    }
    if ((!glowing(a->cat) && !emits(a->cat)) || f->n == MAX_LIGHTS) continue;
    Light *L = &f->lights[f->n++];
    light_color(a, &L->r, &L->g, &L->b);
    L->obj = a->obj;
    L->cat = (uint8_t)a->cat;
    L->glow = glowing(a->cat);
    L->count = a->count;
    L->ghost = false;
    L->dx = L->dy = 0;
    L->bx0 = a->bx0;
    L->by0 = a->by0;
    L->bx1 = a->bx1;
    L->by1 = a->by1;
    L->type = ram[a->obj + OBJ_TYPE];
    obj_anchor(ram, a->obj, &L->ax, &L->ay);
    L->power = fminf(1.0f, 0.4f + (float)a->count / 70.0f);
    L->px[0] = (float)(a->cx / a->count);
    L->py[0] = (float)(a->cy / a->count);
    L->npts = 1;
    /* Histórico: o mesmo objeto no quadro anterior, perto daqui. */
    const Light *o = find_light(prev, L->obj);
    if (o && a->cat != CAT_CHARGE && o->type == L->type && fabsf(o->px[0] - L->px[0]) <= TRAIL_JUMP &&
        fabsf(o->py[0] - L->py[0]) <= TRAIL_JUMP) {
      for (int i = 0; i < o->npts && L->npts < TRAIL_POINTS; i++) {
        L->px[L->npts] = o->px[i];
        L->py[L->npts] = o->py[i];
        L->npts++;
      }
    }
  }

  /* Aura: enquanto a carga existe, na cor das faíscas (vistas há pouco),
   * pulsando. */
  if (s_aura && play && ram[CHARGE_OBJ + OBJ_ALIVE] && s_tick - s_charge_tick <= 8) {
    float k = 0.55f + 0.3f * sinf((float)s_tick * 0.45f);
    uint32_t r = (uint32_t)(s_charge_r * k * 255.0f), g = (uint32_t)(s_charge_g * k * 255.0f),
             b = (uint32_t)(s_charge_b * k * 255.0f);
    f->aura = r | g << 8 | b << 16 | 0xFF000000u;
  }
  if (build_mask(f->ent, f->cat, f->aura, w, h, f->mask, f->color)) f->has_color = true;
  if (f->scenery) f->has_emit = scenery_mask(f, f->layers, f->colors, w, h, f->mask, s_light ? f->emit : NULL);
  if (play) add_ghosts(f, prev, ram);

  if (s_trail && play && player && dashing(ram)) push_stamp(f, player);
  f->has_player = s_shadow && play && player && layers;
  if (f->has_player) {
    f->pcx = (float)(player->cx / player->count);
    f->pcy = (float)(player->cy / player->count);
    f->pbx0 = player->bx0;
    f->pby0 = player->by0;
    f->pbx1 = player->bx1;
    f->pby1 = player->by1;
  }
}

/* ---- rastro do dash ------------------------------------------------------ */

const uint32_t *mmx1_glow_image(SnesPresent which, const uint32_t *img, int w, int h) {
  if (!s_trail || !img) return img;
  const Frame *f = which == SNES_PRESENT_PREVIOUS ? &s_frames[s_cur ^ 1] : &s_frames[s_cur];
  if (f->w != w || f->h != h) return img;
  const uint8_t *ent = which == SNES_PRESENT_MIDDLE ? snes_frame_interp_glow() : f->ent;
  if (!ent) return img;
  /* Do mais velho para o mais novo, para o mais novo ficar por cima. */
  const Stamp *draw[AFTER_COUNT];
  int nd = 0;
  for (int k = AFTER_COUNT; k >= 1; k--) {
    long want = f->tick - (long)k * AFTER_STEP;
    for (int i = 0; i < STAMPS; i++)
      if (s_stamps[i].tick && s_stamps[i].tick == want) draw[nd++] = &s_stamps[i];
  }
  if (!nd) return img;
  memcpy(s_trail_img, img, (size_t)w * h * 4);
  int left, right;
  wide_bars(w, &left, &right);
  int extra = (w - 256) / 2;
  for (int d = 0; d < nd; d++) {
    const Stamp *s = draw[d];
    int age = (int)((f->tick - s->tick) / AFTER_STEP); /* 1 a AFTER_COUNT */
    float a = 0.7f - 0.17f * (float)age;
    int ox = s->wx - f->camx + extra, oy = s->wy - f->camy;
    for (int y = 0; y < s->h; y++) {
      int ty = oy + y;
      if (ty < 0 || ty >= h) continue;
      for (int x = 0; x < s->w; x++) {
        int tx = ox + x;
        uint32_t sp = s->pix[y * STAMP_MAX + x];
        if (!sp || tx < left || tx >= w - right) continue;
        size_t p = (size_t)ty * w + tx;
        uint8_t e = ent[p];
        if (e && f->cat[e - 1] == CAT_PLAYER) continue; /* atrás do X de agora */
        /* Cor do X puxada para o ciano, misturada com o fundo. */
        float sr = (float)(sp & 0xFF) * 0.5f + 0.5f * 90.0f, sg = (float)((sp >> 8) & 0xFF) * 0.5f + 0.5f * 200.0f,
              sb = (float)((sp >> 16) & 0xFF) * 0.5f + 0.5f * 255.0f;
        uint32_t bp = s_trail_img[p];
        float br = (float)(bp & 0xFF), bg = (float)((bp >> 8) & 0xFF), bb = (float)((bp >> 16) & 0xFF);
        uint32_t r = (uint32_t)(br + (sr - br) * a), g = (uint32_t)(bg + (sg - bg) * a),
                 b = (uint32_t)(bb + (sb - bb) * a);
        s_trail_img[p] = r | g << 8 | b << 16 | (bp & 0xFF000000u);
      }
    }
  }
  return s_trail_img;
}

/* ---- apresentação -------------------------------------------------------- */

/* Rastro de uma luz: manchas a cada 0,75 px pela linha das posições, mais
 * finas e fracas para trás. A força de cada mancha é dividida pela soma das
 * vizinhas, para a linha ter o brilho pedido. */
static void emit_trail(const Light *L, float hx, float hy) {
  const float step = 0.75f, len_frames = 7.0f;
  float ax = hx, ay = hy;
  for (int k = 1; k < L->npts; k++) {
    float bx = L->px[k], by = L->py[k];
    float dx = bx - ax, dy = by - ay;
    float len = sqrtf(dx * dx + dy * dy);
    if (len > 70.0f) break;
    if (len >= 0.5f) {
      int n = (int)(len / step) + 1;
      for (int i = 0; i < n; i++) {
        float t = (float)i / (float)n;
        float w0 = 1.0f - ((float)(k - 1) + t) / len_frames;
        if (w0 <= 0) return;
        float rad = 1.6f + 2.2f * w0;
        float inten = powf(w0, 1.5f) * 0.55f * L->power * step / (rad * 1.772f);
        int a = (int)(inten * 255.0f + 0.5f);
        if (a <= 0) continue;
        if (a > 255) a = 255;
        uint32_t rgba = (uint32_t)(L->r * 255.0f) << 24 | (uint32_t)(L->g * 255.0f) << 16 |
                        (uint32_t)(L->b * 255.0f) << 8 | (uint32_t)a;
        video_glow_spot(ax + dx * t, ay + dy * t, rad, rgba);
      }
    }
    ax = bx;
    ay = by;
  }
}

/* Luz no cenário: peso de cada código do mapa das camadas e as luzes. BG1 é
 * o terreno da fase; BG2, o fundo distante (paralaxe); BG3, efeitos por cima
 * em algumas fases. Sprites de objetos recebem luz, os da HUD não, e quem
 * emite a luz recebe pouco (não estoura). */
#define LIGHT_BACKDROP 0.30f
#define LIGHT_BG1 1.00f
#define LIGHT_BG2 0.40f
#define LIGHT_BG3 0.55f
#define LIGHT_BG4 0.30f
#define LIGHT_OBJ 0.85f
#define LIGHT_EMITTER 0.25f

/* Sombra: luz bloqueada (VideoShadow). As luzes (tiros, tiros de inimigo,
 * explosões) ficam no plano dos personagens; o cenário que recebe, um pouco
 * atrás. A sombra é a luz que não chega: só existe onde a luz chegaria, e
 * some com ela. Projeta o X (as partes e a Ride Armor, CAT_PLAYER) e os
 * outros objetos do jogo (inimigos, itens, pedaços); quem emite não. O X não
 * projeta abaixo dos próprios pés (o chão em que pisa), e nenhum objeto
 * bloqueia uma fonte que está dentro dele (a explosão sobre o inimigo, a
 * carga no X). A luz bloqueada também escurece o pixel na proporção da luz
 * que chegaria ali (SHADOW_DARK): sem isso a sombra quase não se via, e ela
 * continua sumindo junto com a luz. Recebe o terreno (BG1) e menos o BG3; o fundo distante, a cor de
 * fundo, tiles com prioridade, sprites e HUD não.
 *
 * Fontes: as luzes perto umas das outras (os pedaços de uma explosão, um
 * tiro carregado) viram uma fonte só, no centro delas, pesando a força: uma
 * sombra que acompanha o clarão, em vez de uma por pedaço piscando. Valem as
 * quatro mais fortes; as luzes das outras passam por tudo. A carga em volta
 * do X não faz sombra (vem dele). Raio da fonte (penumbra) pela força e pelo
 * espalhamento do grupo.
 *
 * Com a luz no cenário desligada, a sombra traz uma luz própria mais fraca
 * (SHADOW_ONLY_*), só para ter de onde sair. Ver docs/context/mmx1-brilho.md,
 * "Sombra do X". */
#define SHADOW_DEPTH 0.35f   /* D / (D + h): a sombra 1,5 vez maior, centrada na luz */
#define SHADOW_GROUP 40.0f   /* luzes até essa distância do grupo entram nele */
#define SHADOW_INSIDE 3      /* fonte até essa distância da caixa de um objeto: ele não a bloqueia */
#define SHADOW_DARK 2.0f     /* luz bloqueada que escurece o desenho (com a luz no cenário) */
#define SHADOW_ONLY_POWER 0.6f
static const float k_shadow_receiver[5] = {0.0f, 1.00f, 0.0f, 0.60f, 0.0f}; /* fundo, BG1 a BG4 */
static const float k_shadow_only_weight[5] = {0.0f, 0.55f, 0.0f, 0.35f, 0.0f};
#define SHADOW_ONLY_OBJ 0.35f

static void shadow_sources(VideoShadow *sh, const Frame *ents, const Frame *f, const uint8_t *layers, int w, int h,
                           VideoLight *lights, const uint8_t *cats, int n, float scale) {
  memset(sh, 0, sizeof(*sh));
  for (int i = 0; i < 5; i++) sh->receiver[i] = k_shadow_receiver[i];
  for (int e = 0; e < 128; e++) {
    if (!ents->world[e]) continue;
    uint8_t cat = ents->cat[e];
    if (cat == CAT_PLAYER) sh->caster[0x80 | e] = VIDEO_CAST_MAIN;
    else if (!emits(cat)) sh->caster[0x80 | e] = VIDEO_CAST_OTHER;
  }
  sh->depth = SHADOW_DEPTH;
  sh->floor_y = (float)f->pby1;
  sh->dark = SHADOW_DARK / scale;
  /* Das mais fortes para as mais fracas: as fortes decidem os grupos. */
  int order[VIDEO_MAX_LIGHTS];
  for (int i = 0; i < n; i++) order[i] = i;
  for (int i = 1; i < n; i++)
    for (int j = i; j > 0 && lights[order[j]].power > lights[order[j - 1]].power; j--) {
      int t = order[j];
      order[j] = order[j - 1];
      order[j - 1] = t;
    }
  float wsum[VIDEO_MAX_SHADOWS] = {0}, sx[VIDEO_MAX_SHADOWS] = {0}, sy[VIDEO_MAX_SHADOWS] = {0};
  float pmax[VIDEO_MAX_SHADOWS] = {0};
  int ns = 0;
  for (int k = 0; k < n; k++) {
    int i = order[k];
    lights[i].shadow = 0;
    if (cats[i] == CAT_CHARGE) continue;
    int s = 0;
    for (; s < ns; s++) {
      float dx = lights[i].x - sx[s] / wsum[s], dy = lights[i].y - sy[s] / wsum[s];
      if (dx * dx + dy * dy <= SHADOW_GROUP * SHADOW_GROUP) break;
    }
    if (s == ns) {
      if (ns == VIDEO_MAX_SHADOWS) continue;
      ns++;
    }
    float wgt = lights[i].power + 0.01f;
    wsum[s] += wgt;
    sx[s] += lights[i].x * wgt;
    sy[s] += lights[i].y * wgt;
    if (lights[i].power > pmax[s]) pmax[s] = lights[i].power;
    lights[i].shadow = s + 1;
  }
  sh->n = ns;
  for (int s = 0; s < ns; s++) {
    float cx = sx[s] / wsum[s], cy = sy[s] / wsum[s];
    /* Espalhamento: a luz mais longe do centro do grupo. */
    float spread = 0;
    for (int i = 0; i < n; i++) {
      if (lights[i].shadow != s + 1) continue;
      float dx = lights[i].x - cx, dy = lights[i].y - cy;
      spread = fmaxf(spread, sqrtf(dx * dx + dy * dy));
    }
    sh->x[s] = cx;
    sh->y[s] = cy;
    sh->size[s] = fminf(3.0f + 5.0f * pmax[s] + 0.4f * spread, 14.0f);
  }
  if (!ns) return;
  /* Caixa de cada objeto pelos pixels dele (as partes do X contam como um);
   * o objeto com uma fonte dentro da caixa não bloqueia essa fonte. */
  int bx0[128], by0[128], bx1[128], by1[128];
  for (int e = 0; e < 128; e++) {
    bx0[e] = by0[e] = 1 << 20;
    bx1[e] = by1[e] = -1;
  }
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      uint8_t c = layers[(size_t)y * w + x];
      if (!(c & 0x80)) continue;
      int e = c & 0x7F;
      if (!sh->caster[c]) continue;
      if (x < bx0[e]) bx0[e] = x;
      if (x > bx1[e]) bx1[e] = x;
      if (y < by0[e]) by0[e] = y;
      if (y > by1[e]) by1[e] = y;
    }
  for (int e = 0; e < 128; e++) {
    if (!sh->caster[0x80 | e] || bx1[e] < 0) continue;
    bool main = (sh->caster[0x80 | e] & 3u) == VIDEO_CAST_MAIN;
    uint16_t own = ents->owner[e];
    int x0 = bx0[e], y0 = by0[e], x1 = bx1[e], y1 = by1[e];
    for (int k = 0; k < 128; k++) {
      if (k == e || !sh->caster[0x80 | k] || bx1[k] < 0) continue;
      bool same = main ? (sh->caster[0x80 | k] & 3u) == VIDEO_CAST_MAIN : ents->owner[k] == own;
      if (!same) continue;
      if (bx0[k] < x0) x0 = bx0[k];
      if (by0[k] < y0) y0 = by0[k];
      if (bx1[k] > x1) x1 = bx1[k];
      if (by1[k] > y1) y1 = by1[k];
    }
    for (int s = 0; s < ns; s++)
      if (sh->x[s] >= x0 - SHADOW_INSIDE && sh->x[s] <= x1 + 1 + SHADOW_INSIDE && sh->y[s] >= y0 - SHADOW_INSIDE &&
          sh->y[s] <= y1 + 1 + SHADOW_INSIDE)
        sh->caster[0x80 | e] |= (uint8_t)VIDEO_CAST_SKIP(s);
  }
}

/* Escuro revelado pela luz (com a luz no cenário): na parte apagada da fase
 * do Spark Mandrill o jogo escurece o cenário subtraindo uma cor fixa (30 de
 * 31 apagado, 15 na luz que pisca; $2131 subtrai, BG1 a BG4 e fundo, sprites
 * não) e a paleta não muda. Onde chega a luz dos tiros, da carga e das
 * explosões, a subtração é desfeita na proporção dela e o cenário aparece
 * com as cores de verdade. Vale para qualquer escurecimento por subtração de
 * cor fixa, jogando (relato do usuário, 21/12/2026). */
#define REVEAL_GAIN 2.5f
/* Só escuro de verdade: a introdução subtrai 1 a 3 de 31 no cenário da
 * estrada (um leve escurecimento), que fica como está. */
#define REVEAL_MIN 8

static bool reveal_setup(VideoReveal *r, const uint8_t *colors, int w) {
  SnesColorMath m;
  const uint16_t *cgram = snes_frame_cgram();
  if (!colors || !cgram || !snes_frame_color_math(&m)) return false;
  if (!m.subtract || m.half || !m.fixed_only || !m.always || !m.brightness) return false;
  if (m.fixed[0] < REVEAL_MIN && m.fixed[1] < REVEAL_MIN && m.fixed[2] < REVEAL_MIN) return false;
  float k = (float)m.brightness / 15.0f;
  for (int i = 0; i < 256; i++) {
    uint16_t v = cgram[i];
    for (int c = 0; c < 3; c++) {
      int x = (v >> (5 * c)) & 31;
      r->palette[i * 4 + c] = (uint8_t)((float)((x << 3) | (x >> 2)) * k + 0.5f);
    }
    r->palette[i * 4 + 3] = 255;
  }
  for (int c = 0; c < 3; c++) r->sub[c] = (float)m.fixed[c] / 31.0f * k;
  r->layer[0] = m.layer[5];
  for (int i = 0; i < 4; i++) r->layer[1 + i] = m.layer[i];
  r->colors = colors;
  r->pitch = w;
  r->gain = REVEAL_GAIN;
  static int log = -1;
  if (log < 0) log = getenv("MMX_REVEAL_LOG") != NULL;
  if (log)
    fprintf(stderr, "reveal: fase %d, cor fixa %d,%d,%d, camadas %d%d%d%d%d\n", snes_frame_wram()[0x1F7A], m.fixed[0],
            m.fixed[1], m.fixed[2], r->layer[0], r->layer[1], r->layer[2], r->layer[3], r->layer[4]);
  return true;
}

static void present_light(SnesPresent which, const Frame *cur, const Frame *f, int w, int h, const uint8_t *emit) {
  const uint8_t *layers = which == SNES_PRESENT_MIDDLE ? snes_frame_interp_layers() : f->layers;
  /* A imagem do meio usa as entradas do OAM do último quadro. */
  const Frame *ents = which == SNES_PRESENT_MIDDLE ? cur : f;
  if (!layers) return;
  float weight[256];
  for (int i = 0; i < 256; i++) weight[i] = 0;
  /* Profundidade: só o fundo distante. */
  static VideoDepth depth;
  if (f->depth) {
    memset(depth.weight, 0, sizeof(depth.weight));
    depth.weight[DEPTH_CODE] = 1.0f;
    memcpy(depth.haze, f->haze, sizeof(depth.haze));
  }
  bool shadow = s_shadow && f->has_player;
  if (!s_light && !shadow) {
    if (f->depth) video_upload_light(layers, w, h, w, weight, NULL, 0, NULL, 1.0f, &depth, NULL);
    return;
  }
  if (s_light) {
    weight[0] = LIGHT_BACKDROP;
    weight[1] = LIGHT_BG1;
    weight[2] = LIGHT_BG2;
    weight[3] = LIGHT_BG3;
    weight[4] = LIGHT_BG4;
    for (int i = 1; i <= 4; i++) weight[0x40 | i] = weight[i]; /* tiles com prioridade */
    for (int e = 0; e < 128; e++)
      if (ents->world[e]) weight[0x80 | e] = ents->cat[e] && emits(ents->cat[e]) ? LIGHT_EMITTER : LIGHT_OBJ;
  } else {
    /* Só a sombra: a luz própria, mais fraca, no terreno e nos objetos. */
    for (int i = 0; i <= 4; i++) weight[i] = k_shadow_only_weight[i];
    for (int e = 0; e < 128; e++)
      if (ents->world[e] && !(ents->cat[e] && emits(ents->cat[e]))) weight[0x80 | e] = SHADOW_ONLY_OBJ;
  }
  float scale = s_light ? 1.0f : SHADOW_ONLY_POWER;
  VideoLight lights[VIDEO_MAX_LIGHTS];
  uint8_t cats[VIDEO_MAX_LIGHTS];
  int n = 0;
  for (int i = 0; i < f->n; i++) {
    const Light *L = &f->lights[i];
    if (!emits(L->cat)) continue;
    float x = L->px[0], y = L->py[0];
    if (which == SNES_PRESENT_MIDDLE && L->npts >= 2) {
      x = (L->px[0] + L->px[1]) * 0.5f;
      y = (L->py[0] + L->py[1]) * 0.5f;
    }
    VideoLight v = {x, y, 22.0f + 40.0f * L->power, L->r, L->g, L->b, 0.85f * L->power * scale, 0};
    int slot = n;
    if (n == VIDEO_MAX_LIGHTS) {
      /* Cheio: troca a mais fraca, se esta for mais forte. */
      slot = 0;
      for (int k = 1; k < n; k++)
        if (lights[k].power < lights[slot].power) slot = k;
      if (v.power <= lights[slot].power) continue;
    } else {
      n++;
    }
    lights[slot] = v;
    cats[slot] = L->cat;
  }
  static VideoShadow sh;
  if (shadow) shadow_sources(&sh, ents, f, layers, w, h, lights, cats, n, scale);
  static VideoReveal rv;
  const uint8_t *colors = which == SNES_PRESENT_MIDDLE ? snes_frame_interp_colors() : f->colors;
  bool reveal = s_light && n > 0 && playing(snes_frame_wram()) && reveal_setup(&rv, colors, w);
  video_upload_reveal(reveal ? &rv : NULL);
  video_upload_light(layers, w, h, w, weight, lights, n, s_light ? emit : NULL, 1.0f, f->depth ? &depth : NULL,
                     shadow ? &sh : NULL);
}

void mmx1_glow_present(SnesPresent which, int w, int h) {
  if (!s_on) return;
  const Frame *cur = &s_frames[s_cur], *prev = &s_frames[s_cur ^ 1];
  /* Quadro do meio com cenário que brilha: máscara e emissão pelos mapas
   * dele (o cenário rolou). */
  bool mid_scenery = which == SNES_PRESENT_MIDDLE && cur->scenery && cur->w == w && cur->h == h &&
                     snes_frame_interp_layers() && snes_frame_interp_colors();
  bool mid_emit = false;
  const Frame *lf = which == SNES_PRESENT_PREVIOUS ? prev : cur;
  if (s_light || lf->depth || (s_shadow && lf->has_player)) {
    const uint8_t *emit = lf->has_emit ? lf->emit : NULL;
    if (mid_scenery && s_light) {
      memset(s_mid_mask, 0, (size_t)w * h);
      mid_emit = scenery_mask(cur, snes_frame_interp_layers(), snes_frame_interp_colors(), w, h, s_mid_mask, s_mid_emit);
      emit = mid_emit ? s_mid_emit : NULL;
    }
    if (lf->w == w && lf->h == h) present_light(which, cur, lf, w, h, emit);
  }
  if (s_level <= 0 && !s_world && !s_aura && !s_scenery) return;
  const Frame *f = which == SNES_PRESENT_PREVIOUS ? prev : cur;
  if (f->w != w || f->h != h) return;
  const uint8_t *mask = f->mask;
  const uint32_t *color = f->has_color ? f->color : NULL;
  if (which == SNES_PRESENT_MIDDLE) {
    /* A imagem do meio tem os sprites do último quadro (as entradas dele),
     * sem os fantasmas: eles vão no meio do caminho desde o quadro desenhado
     * (o anterior). */
    const uint8_t *map = snes_frame_interp_glow();
    if (!map) return;
    if (s_mid_dirty) memset(s_mid_color, 0, sizeof(s_mid_color));
    s_mid_dirty = build_mask(map, cur->cat, cur->aura, w, h, s_mid_mask, s_mid_color);
    if (mid_scenery) scenery_mask(cur, snes_frame_interp_layers(), snes_frame_interp_colors(), w, h, s_mid_mask, NULL);
    if (prev->w == w && prev->h == h) {
      int left, right;
      wide_bars(w, &left, &right);
      for (int i = 0; i < cur->n; i++) {
        const Light *L = &cur->lights[i];
        if (!L->ghost) continue;
        const Light *o = find_light(prev, L->obj);
        if (!o) continue;
        paint_ghost(prev, o, L->dx / 2, L->dy / 2, s_mid_mask, s_mid_color, w, h, left, right);
        s_mid_dirty = true;
      }
    }
    mask = s_mid_mask;
    color = s_mid_dirty ? s_mid_color : NULL;
  }
  video_upload_glow(mask, w, h, w);
  if (color) video_upload_glow_color(color, w, h, w);
  for (int i = 0; i < f->n; i++) {
    const Light *L = &f->lights[i];
    if (L->npts < 2 || !L->glow) continue;
    float hx = L->px[0], hy = L->py[0];
    if (which == SNES_PRESENT_MIDDLE) {
      /* No quadro do meio a cabeça fica entre a posição de agora e a anterior. */
      hx = (L->px[0] + L->px[1]) * 0.5f;
      hy = (L->py[0] + L->py[1]) * 0.5f;
    }
    emit_trail(L, hx, hy);
  }
}

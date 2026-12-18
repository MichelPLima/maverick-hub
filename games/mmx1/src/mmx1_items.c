/* Itens da fase no widescreen do X1: ver mmx1_items.h e "Itens da fase" em
 * docs/context/mmx1-widescreen.md. */
#include "mmx1_items.h"

#include <stddef.h>
#include <stdint.h>

#include "snes_frame.h"

#define RAM_MODE 0x00D1     /* 2 da seleção de fases em diante */
#define RAM_SUBMODE 0x00D2  /* com $D1 = 2: 0 seleção, 2 apresentação do chefe, 4 jogando */
#define RAM_STAGE_STATE 0x00D3 /* com $D2 = 4: 4 jogando, 8 chefe vencido, $0A saída da fase */
#define STAGE_EXIT 0x0A
#define RAM_STAGE 0x1F7A    /* fase atual: 0 introdução, 1-8 chefes (ordem das armas), 9+ Sigma */
#define RAM_UPGRADES 0x1F99 /* bits 0-3 armadura, 4-7 sub-tanques */
#define RAM_HEARTS 0x1F9C   /* um bit por coração */
#define RAM_BOSS_BAR 0x1F0E /* objeto do chefe com barra na tela (16 bits); 0 = nenhum */
#define RAM_CURSOR_X 0x0E6D /* cursor da seleção de fases (objeto em $0E68), 16 bits */
#define RAM_CURSOR_Y 0x0E70

/* Peça da armadura: bit em $1F99 (a ROM pega em $86D3D5 pelo índice da peça,
 * que sai da fase pela tabela em $86D362). */
#define ARMOR_HELMET 0x01
#define ARMOR_ARMS 0x02
#define ARMOR_BODY 0x04
#define ARMOR_LEGS 0x08

/* O que cada fase tem, conferido na lista de objetos de cada uma (fila 0: id
 * 11 coração e id 5 sub-tanque, com o bit em +$0B do objeto; fila 3: id 77
 * cápsula da armadura). */
typedef struct StageItems {
  uint8_t heart; /* bit em $1F9C */
  uint8_t tank;  /* bit em $1F99 (4-7); 0 = a fase não tem */
  uint8_t armor; /* bit em $1F99 (0-3); 0 = a fase não tem */
} StageItems;

static const StageItems k_stage[] = {
    {0x00, 0x00, 0},           /* 0 introdução */
    {0x80, 0x00, 0},           /* 1 Launch Octopus */
    {0x08, 0x00, ARMOR_BODY},  /* 2 Sting Chameleon */
    {0x02, 0x20, 0},           /* 3 Armored Armadillo */
    {0x10, 0x80, ARMOR_ARMS},  /* 4 Flame Mammoth */
    {0x04, 0x10, ARMOR_HELMET},/* 5 Storm Eagle */
    {0x40, 0x40, 0},           /* 6 Spark Mandrill */
    {0x20, 0x00, 0},           /* 7 Boomer Kuwanger */
    {0x01, 0x00, ARMOR_LEGS},  /* 8 Chill Penguin */
};
#define STAGE_COUNT ((int)(sizeof(k_stage) / sizeof(k_stage[0])))

/* Seleção de fases: posição do cursor em cada chefe. O $1E65 guarda a fase
 * escolhida, mas não muda quando o cursor vai para a porta do centro ou para
 * as caixas dos cantos (STAGE, MAP, SPEC, MEGA MAN). */
typedef struct CursorStage {
  uint8_t x, y, stage;
} CursorStage;

static const CursorStage k_cursor[] = {
    {104, 40, 1}, {152, 184, 2}, {56, 88, 3}, {200, 88, 4},
    {56, 136, 5}, {104, 184, 6}, {200, 136, 7}, {152, 40, 8},
};

/* ---- Desenho -------------------------------------------------------------
 * Cores em 5 bits por canal, como as da CGRAM: as da moldura são as mesmas da
 * barra de vida e do emblema do X. */
typedef struct Color5 {
  char ch;
  uint8_t r, g, b;
} Color5;

static const Color5 k_palette[] = {
    {'g', 3, 3, 3},    /* contorno */
    {'d', 31, 31, 31}, /* branco da moldura e do fundo */
    {'Y', 17, 17, 17}, /* chanfro cinza */
    {'y', 31, 24, 0},  /* amarelo da energia da barra de vida */
    {'n', 5, 26, 31},  /* azul claro do emblema do X */
    {'p', 5, 15, 24},  /* azul do emblema */
    {'q', 3, 8, 16},   /* azul escuro */
    {'R', 29, 4, 6},   /* vermelho */
    {'r', 18, 2, 4},   /* vermelho escuro */
    {'P', 31, 19, 21}, /* rosa */
};

#define BOX_W 14
#define BOX_H 16
#define GLYPH_W 12
#define GLYPH_H 10
#define BOX_GAP 2
#define BOX_TOP 12   /* primeira linha da barra de vida */
#define BOX_RIGHT 10 /* a barra de vida fica a 9 px da borda esquerda; aqui, espelhada */

/* Moldura (o mesmo arredondado do pé da barra de vida); o meio é
 * "g" + glifo + "g", com '.' do glifo em branco. */
static const char *const k_box_top[3] = {"..gggggggggg..", ".gYYYYYYYYYYg.", "gYddddddddddYg"};
static const char *const k_box_bottom[3] = {"gYddddddddddYg", ".gYYYYYYYYYYg.", "..gggggggggg.."};

static const char *const k_glyph_heart[GLYPH_H] = {
    "............", "..ggg..ggg..", ".gPPRggRRRg.", ".gPdRRRRRrg.", ".gPRRRRRRrg.",
    ".gRRRRRRRrg.", "..gRRRRRrg..", "...gRRRrg...", "....gRrg....", ".....gg.....",
};

/* Sub-tanque: um tanque cheio com os gomos da barra de vida. */
static const char *const k_glyph_tank[GLYPH_H] = {
    "....gggg....", "...gYddYg...", "..gggggggg..", "..gYyddyYg..", "..gYggggYg..",
    "..gYyddyYg..", "..gYggggYg..", "..gYyddyYg..", "..gYggggYg..", "..gggggggg..",
};

static const char *const k_glyph_helmet[GLYPH_H] = {
    "....gggg....", "..ggnnnpgg..", ".gnndnnpppg.", ".gnnnRRpppg.", "gnnnRPdRppqg",
    "gnnngRRgpqqg", "gnngggggggqg", "gnng....gpqg", "gnpg....gpqg", ".gg......gg.",
};

static const char *const k_glyph_body[GLYPH_H] = {
    "............", ".ggg....ggg.", "gnnpgggggpqg", "gndnnnnnppqg", "gnnnnnnpppqg",
    ".ggnnnnppgg.", "..gnnnpppg..", "..gqqqqqqg..", "..gnnppqqg..", "...gggggg...",
};

/* Braço: o canhão com um tiro carregado. */
static const char *const k_glyph_arms[GLYPH_H] = {
    "............", "............", "gggggg......", "gnnnppg..gg.", "gnddnppggyyg",
    "gnnnpppgyddg", "gnnpppqggyyg", "gpppqqg..gg.", "gggggg......", "............",
};

static const char *const k_glyph_legs[GLYPH_H] = {
    "...gggg.....", "...gnnpg....", "...gndpg....", "...gnnpg....", "..gnnnppg...",
    "..gndnpppgg.", ".gnnnnpppqqg", ".gnnpppppppg", ".gqqqqqqqqqg", ".ggggggggggg",
};

static bool s_enabled = true;

static uint32_t color_rgba(const Color5 *c, int brightness) {
  unsigned r = (unsigned)((c->r << 3) | (c->r >> 2)) * (unsigned)brightness / 15u;
  unsigned g = (unsigned)((c->g << 3) | (c->g >> 2)) * (unsigned)brightness / 15u;
  unsigned b = (unsigned)((c->b << 3) | (c->b >> 2)) * (unsigned)brightness / 15u;
  return r | (g << 8) | (b << 16) | 0xFF000000u;
}

static void draw_row(uint32_t *row, const char *s, const uint32_t lut[128]) {
  for (int x = 0; s[x]; x++)
    if (s[x] != '.') row[x] = lut[(unsigned char)s[x] & 127];
}

static void draw_box(uint32_t *image, int w, int x0, int y0, const char *const glyph[GLYPH_H], const uint32_t lut[128]) {
  for (int i = 0; i < 3; i++) draw_row(image + (size_t)(y0 + i) * w + x0, k_box_top[i], lut);
  for (int i = 0; i < GLYPH_H; i++) {
    uint32_t *row = image + (size_t)(y0 + 3 + i) * w + x0;
    row[0] = row[BOX_W - 1] = lut['g'];
    for (int x = 0; x < GLYPH_W; x++) {
      char ch = glyph[i][x];
      row[1 + x] = lut[(unsigned char)(ch == '.' ? 'd' : ch) & 127];
    }
  }
  for (int i = 0; i < 3; i++) draw_row(image + (size_t)(y0 + 3 + GLYPH_H + i) * w + x0, k_box_bottom[i], lut);
}

static uint16_t ram16(const uint8_t *r, unsigned addr) { return (uint16_t)(r[addr] | (r[addr + 1] << 8)); }

/* Fase cujos itens aparecem agora, ou -1. */
static int shown_stage(const uint8_t *r) {
  if (r[RAM_MODE] != 2) return -1; /* título, menus, senha, demonstração */
  if (r[RAM_SUBMODE] == 0) {
    unsigned cx = ram16(r, RAM_CURSOR_X), cy = ram16(r, RAM_CURSOR_Y);
    for (size_t i = 0; i < sizeof(k_cursor) / sizeof(k_cursor[0]); i++)
      if (cx == k_cursor[i].x && cy == k_cursor[i].y) return k_cursor[i].stage;
    return -1;
  }
  if (r[RAM_SUBMODE] != 4) return -1;       /* apresentação do chefe, fim de fase */
  if (ram16(r, RAM_BOSS_BAR)) return -1;    /* a barra do chefe fica nesse lugar */
  if (r[RAM_STAGE_STATE] == STAGE_EXIT) return -1; /* teletransporte e tela da arma nova */
  return r[RAM_STAGE] < STAGE_COUNT ? r[RAM_STAGE] : -1;
}

static void overlay(uint32_t *image, int w, int h, int brightness, void *user) {
  (void)user;
  int extra = (w - 256) / 2;
  if (!s_enabled || brightness <= 0 || extra < BOX_RIGHT + BOX_W) return;
  const uint8_t *r = snes_frame_wram();
  if (!r) return;
  int stage = shown_stage(r);
  if (stage < 0) return;
  const StageItems *it = &k_stage[stage];
  const char *const *missing[3];
  int n = 0;
  if (it->heart && !(r[RAM_HEARTS] & it->heart)) missing[n++] = k_glyph_heart;
  if (it->tank && !(r[RAM_UPGRADES] & it->tank)) missing[n++] = k_glyph_tank;
  if (it->armor && !(r[RAM_UPGRADES] & it->armor)) {
    switch (it->armor) {
      case ARMOR_HELMET: missing[n++] = k_glyph_helmet; break;
      case ARMOR_ARMS: missing[n++] = k_glyph_arms; break;
      case ARMOR_BODY: missing[n++] = k_glyph_body; break;
      default: missing[n++] = k_glyph_legs; break;
    }
  }
  if (!n || BOX_TOP + n * (BOX_H + BOX_GAP) > h) return;
  uint32_t lut[128] = {0};
  for (size_t i = 0; i < sizeof(k_palette) / sizeof(k_palette[0]); i++)
    lut[(unsigned char)k_palette[i].ch] = color_rgba(&k_palette[i], brightness);
  int x0 = w - BOX_RIGHT - BOX_W + 1;
  for (int i = 0; i < n; i++) {
    draw_box(image, w, x0, BOX_TOP + i * (BOX_H + BOX_GAP), missing[i], lut);
    /* Os emblemas não são do jogo: a profundidade desfocava o de cima do
     * fundo distante (relato do Odin, 18/12/2026). */
    snes_frame_overlay_claim(x0, BOX_TOP + i * (BOX_H + BOX_GAP), BOX_W, BOX_H);
  }
}

void mmx1_items_init(void) { snes_frame_set_overlay(overlay, NULL); }

void mmx1_items_set_enabled(bool on) { s_enabled = on; }

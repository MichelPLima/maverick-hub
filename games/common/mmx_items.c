/* Itens da fase no widescreen: ver mmx_items.h. */
#include "mmx_items.h"

#include <stddef.h>

#include "snes_frame.h"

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
    {'O', 31, 18, 4},  /* laranja */
    {'o', 21, 10, 2},  /* laranja escuro */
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

/* Ride Armor de frente: a cabine azul e os dois braços. */
static const char *const k_glyph_ride[GLYPH_H] = {
    "...gggggg...", "..gOOOOOOg..", "gggOggggOggg", "gOgOgnngOgOg", "gOOOgnpgOOOg",
    "gogOOOOOOgog", "gYgoooooogYg", "ggggYggYgggg", "..gYYggYYg..", "..gggggggg..",
};

static const char *const k_glyph_chip[GLYPH_H] = {
    "...g.gg.g...", "..gggggggg..", ".ggnnnnppgg.", "..gnyyyypg..", ".ggnyddyqgg.",
    "..gpyddyqg..", ".ggpyyyyqgg.", "..gpqqqqqg..", "..gggggggg..", "...g.gg.g...",
};

static const char *const *const k_glyphs[MMX_ITEM_COUNT] = {
    [MMX_ITEM_HEART] = k_glyph_heart, [MMX_ITEM_TANK] = k_glyph_tank, [MMX_ITEM_HELMET] = k_glyph_helmet,
    [MMX_ITEM_ARMS] = k_glyph_arms,   [MMX_ITEM_BODY] = k_glyph_body, [MMX_ITEM_LEGS] = k_glyph_legs,
    [MMX_ITEM_RIDE] = k_glyph_ride,   [MMX_ITEM_CHIP] = k_glyph_chip,
};

static bool s_enabled = true;
static MmxItemsMissing s_missing;

static uint32_t color_rgba(const Color5 *c, int brightness) {
  unsigned r = (unsigned)((c->r << 3) | (c->r >> 2)) * (unsigned)brightness / 15u;
  unsigned g = (unsigned)((c->g << 3) | (c->g >> 2)) * (unsigned)brightness / 15u;
  unsigned b = (unsigned)((c->b << 3) | (c->b >> 2)) * (unsigned)brightness / 15u;
  return r | (g << 8) | (b << 16) | 0xFF000000u;
}

void mmx_items_glyph(MmxItem item, uint32_t out[MMX_ITEM_GLYPH_W * MMX_ITEM_GLYPH_H]) {
  uint32_t lut[128] = {0};
  for (size_t i = 0; i < sizeof(k_palette) / sizeof(k_palette[0]); i++)
    lut[(unsigned char)k_palette[i].ch] = color_rgba(&k_palette[i], 15);
  for (int y = 0; y < GLYPH_H; y++)
    for (int x = 0; x < GLYPH_W; x++) {
      char ch = k_glyphs[item][y][x];
      out[y * GLYPH_W + x] = ch == '.' ? 0 : lut[(unsigned char)ch & 127];
    }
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

static void overlay(uint32_t *image, int w, int h, int brightness, void *user) {
  (void)user;
  int extra = (w - 256) / 2;
  if (!s_enabled || !s_missing || brightness <= 0 || extra < BOX_RIGHT + BOX_W) return;
  const uint8_t *ram = snes_frame_wram();
  if (!ram) return;
  MmxItem items[MMX_ITEMS_MAX];
  int n = s_missing(ram, items);
  if (n <= 0 || BOX_TOP + n * (BOX_H + BOX_GAP) > h) return;
  uint32_t lut[128] = {0};
  for (size_t i = 0; i < sizeof(k_palette) / sizeof(k_palette[0]); i++)
    lut[(unsigned char)k_palette[i].ch] = color_rgba(&k_palette[i], brightness);
  int x0 = w - BOX_RIGHT - BOX_W + 1;
  for (int i = 0; i < n; i++) {
    int y0 = BOX_TOP + i * (BOX_H + BOX_GAP);
    draw_box(image, w, x0, y0, k_glyphs[items[i]], lut);
    /* Os emblemas não são do jogo: a profundidade desfocava o de cima do
     * fundo distante (relato do Odin, 18/12/2026). */
    snes_frame_overlay_claim(x0, y0, BOX_W, BOX_H);
  }
}

void mmx_items_init(MmxItemsMissing missing) {
  s_missing = missing;
  snes_frame_set_overlay(overlay, NULL);
}

void mmx_items_leave(void) {
  s_missing = NULL;
  snes_frame_set_overlay(NULL, NULL);
}

void mmx_items_set_enabled(bool on) { s_enabled = on; }

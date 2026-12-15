/*
 * Fonte "pesada" do hub, desenhada para o projeto: maiúsculas e algarismos de
 * 8 linhas com traço de 2 pixels e largura proporcional, para títulos e
 * selos. Só caixa alta (quem chama converte). Três linhas acima para os
 * acentos e duas abaixo para a cedilha.
 *
 * Cada glifo é um texto com 8 linhas separadas por espaço; a largura do
 * glifo é a da primeira linha. '#' acende o pixel.
 */
#include "font_heavy.h"

#include <string.h>

typedef struct {
  unsigned cp;
  const char *rows;
} HeavyGlyph;

static const HeavyGlyph k_glyphs[] = {
    {'A', ".#####. ##...## ##...## ##...## ####### ##...## ##...## ##...##"},
    {'B', "######. ##...## ##...## ######. ##...## ##...## ##...## ######."},
    {'C', ".#####. ##...## ##..... ##..... ##..... ##..... ##...## .#####."},
    {'D', "######. ##...## ##...## ##...## ##...## ##...## ##...## ######."},
    {'E', "####### ##..... ##..... ######. ##..... ##..... ##..... #######"},
    {'F', "####### ##..... ##..... ######. ##..... ##..... ##..... ##....."},
    {'G', ".#####. ##...## ##..... ##..... ##..### ##...## ##...## .######"},
    {'H', "##...## ##...## ##...## ####### ##...## ##...## ##...## ##...##"},
    {'I', "#### .##. .##. .##. .##. .##. .##. ####"},
    {'J', "....## ....## ....## ....## ....## ##..## ##..## .####."},
    {'K', "##...## ##..##. ##.##.. ####... #####.. ##..##. ##...## ##...##"},
    {'L', "##..... ##..... ##..... ##..... ##..... ##..... ##..... #######"},
    {'M', "##...## ###.### ####### ##.#.## ##...## ##...## ##...## ##...##"},
    {'N', "##...## ###..## ####.## ##.#### ##..### ##...## ##...## ##...##"},
    {'O', ".#####. ##...## ##...## ##...## ##...## ##...## ##...## .#####."},
    {'P', "######. ##...## ##...## ##...## ######. ##..... ##..... ##....."},
    {'Q', ".#####. ##...## ##...## ##...## ##...## ##.#.## ##..##. .###.##"},
    {'R', "######. ##...## ##...## ##...## ######. ##.##.. ##..##. ##...##"},
    {'S', ".#####. ##...## ##..... .#####. .....## .....## ##...## .#####."},
    {'T', "###### ..##.. ..##.. ..##.. ..##.. ..##.. ..##.. ..##.."},
    {'U', "##...## ##...## ##...## ##...## ##...## ##...## ##...## .#####."},
    {'V', "##...## ##...## ##...## ##...## .##.##. .##.##. ..###.. ...#..."},
    {'W', "##...## ##...## ##...## ##.#.## ##.#.## ####### ###.### ##...##"},
    {'X', "##...## ##...## .##.##. ..###.. ..###.. .##.##. ##...## ##...##"},
    {'Y', "##..## ##..## ##..## .####. ..##.. ..##.. ..##.. ..##.."},
    {'Z', "####### .....## ....##. ...##.. ..##... .##.... ##..... #######"},
    {'0', ".#####. ##...## ##..### ##.#.## ###..## ##...## ##...## .#####."},
    {'1', ".##. ###. .##. .##. .##. .##. .##. ####"},
    {'2', ".#####. ##...## .....## ....##. ..###.. .##.... ##..... #######"},
    {'3', ".#####. ##...## .....## ..####. .....## .....## ##...## .#####."},
    {'4', "....##. ...###. ..####. .##.##. ##..##. ####### ....##. ....##."},
    {'5', "####### ##..... ##..... ######. .....## .....## ##...## .#####."},
    {'6', ".#####. ##..... ##..... ######. ##...## ##...## ##...## .#####."},
    {'7', "####### .....## ....##. ...##.. ..##... ..##... ..##... ..##..."},
    {'8', ".#####. ##...## ##...## .#####. ##...## ##...## ##...## .#####."},
    {'9', ".#####. ##...## ##...## .###### .....## .....## .....## .#####."},
    {'-', ".... .... .... #### #### .... .... ...."},
    {':', ".. .. ## ## .. ## ## .."},
    {'.', ".. .. .. .. .. .. ## ##"},
    {'!', "## ## ## ## ## .. ## ##"},
    {'?', ".#####. ##...## .....## ...###. ..##... ....... ..##... ..##..."},
    {'/', ".....## ....##. ....##. ...##.. ..##... .##.... .##.... ##....."},
    {'\'', "## ## .. .. .. .. .. .."},
    {'<', "...## ..##. .##.. ##... ##... .##.. ..##. ...##"},
    {'>', "##... .##.. ..##. ...## ...## ..##. .##.. ##..."},
    {',', ".. .. .. .. .. ## ## #."},
    {'+', "...... ..##.. ..##.. ###### ###### ..##.. ..##.. ......"},
    {'(', "..## .##. ##.. ##.. ##.. ##.. .##. ..##"},
    {')', "##.. .##. ..## ..## ..## ..## .##. ##.."},
};
#define GLYPH_N ((int)(sizeof(k_glyphs) / sizeof(k_glyphs[0])))

enum { ACC_ACUTE, ACC_GRAVE, ACC_CIRC, ACC_TILDE, ACC_DIAER, ACC_CEDIL };

/* Acentos de 7 colunas e 2 linhas, centrados sobre a letra. */
static const char *const k_accents[] = {
    "....##. ...##..", /* agudo */
    ".##.... ..##...", /* grave */
    "..###.. .##.##.", /* circunflexo */
    ".###.## ##.###.", /* til */
    ".##.##. .##.##.", /* trema */
    "...##.. ..##...", /* cedilha, abaixo */
};

static const struct {
  unsigned cp;
  char base;
  unsigned char accent;
} k_composed[] = {
    {0xC1, 'A', ACC_ACUTE}, {0xC0, 'A', ACC_GRAVE}, {0xC2, 'A', ACC_CIRC}, {0xC3, 'A', ACC_TILDE},
    {0xC4, 'A', ACC_DIAER}, {0xC9, 'E', ACC_ACUTE}, {0xCA, 'E', ACC_CIRC}, {0xCD, 'I', ACC_ACUTE},
    {0xD3, 'O', ACC_ACUTE}, {0xD4, 'O', ACC_CIRC},  {0xD5, 'O', ACC_TILDE}, {0xDA, 'U', ACC_ACUTE},
    {0xDC, 'U', ACC_DIAER}, {0xC7, 'C', ACC_CEDIL}, {0xD1, 'N', ACC_TILDE},
};
#define COMPOSED_N ((int)(sizeof(k_composed) / sizeof(k_composed[0])))

static int row_width(const char *rows) {
  int w = 0;
  while (rows[w] && rows[w] != ' ') w++;
  return w;
}

static int base_index(char c) {
  for (int i = 0; i < GLYPH_N; i++)
    if (k_glyphs[i].cp == (unsigned)c) return i;
  return -1;
}

static void paint(uint8_t *atlas, int atlas_w, int gx, int gy, int x0, int y0, const char *rows, int max_y) {
  int y = y0;
  for (const char *p = rows; *p && y < max_y; y++) {
    for (int x = 0; p[x] && p[x] != ' '; x++)
      if (p[x] == '#' && x0 + x >= 0 && x0 + x < HEAVY_CELL_W) atlas[(size_t)(gy + y) * atlas_w + gx + x0 + x] = 255;
    while (*p && *p != ' ') p++;
    while (*p == ' ') p++;
  }
}

int heavy_slot_count(void) { return GLYPH_N + COMPOSED_N; }

int heavy_width(int slot) {
  if (slot < 0) return 0;
  if (slot < GLYPH_N) return row_width(k_glyphs[slot].rows);
  return row_width(k_glyphs[base_index(k_composed[slot - GLYPH_N].base)].rows);
}

void heavy_build(uint8_t *atlas, int atlas_w) {
  int n = heavy_slot_count(), per_row = atlas_w / HEAVY_CELL_W;
  memset(atlas, 0, (size_t)atlas_w * HEAVY_CELL_H * ((n + per_row - 1) / per_row));
  for (int slot = 0; slot < n; slot++) {
    int gx = (slot % per_row) * HEAVY_CELL_W, gy = (slot / per_row) * HEAVY_CELL_H;
    if (slot < GLYPH_N) {
      paint(atlas, atlas_w, gx, gy, 0, HEAVY_ACCENT_ROWS, k_glyphs[slot].rows, HEAVY_CELL_H);
      continue;
    }
    int c = slot - GLYPH_N;
    const char *base = k_glyphs[base_index(k_composed[c].base)].rows;
    paint(atlas, atlas_w, gx, gy, 0, HEAVY_ACCENT_ROWS, base, HEAVY_CELL_H);
    int accent = k_composed[c].accent;
    int ax = (row_width(base) - 7) / 2;
    int ay = accent == ACC_CEDIL ? HEAVY_ACCENT_ROWS + HEAVY_BODY_H : 0;
    paint(atlas, atlas_w, gx, gy, ax, ay, k_accents[accent], HEAVY_CELL_H);
  }
}

int heavy_slot(unsigned cp) {
  for (int i = 0; i < GLYPH_N; i++)
    if (k_glyphs[i].cp == cp) return i;
  for (int i = 0; i < COMPOSED_N; i++)
    if (k_composed[i].cp == cp) return GLYPH_N + i;
  return -1;
}

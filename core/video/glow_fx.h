/*
 * Contas dos aprimoramentos visuais que não dependem do console: a cor e o
 * lugar de uma luz a partir dos pixels de um objeto, o rastro dela, as
 * fontes de sombra, a névoa do fundo distante e as imagens do rastro do dash.
 * Quem usa: games/common/mmx_glow.c (SNES) e backends/psx/app/psx_glow.c. A
 * técnica está em docs/context/mmx1-brilho.md.
 *
 * Mapa de códigos: um byte por pixel da imagem do jogo, dizendo de onde ele
 * veio. Cada console tem os seus códigos.
 */
#ifndef MMX_CORE_GLOW_FX_H
#define MMX_CORE_GLOW_FX_H

#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "options/options.h"
#include "video/video.h"

/* --- opções ------------------------------------------------------------------ */

/* As de "<id>.visual.*", iguais em todos os jogos. */
typedef struct GlowOptions {
  int level;    /* glow (off, soft, normal, strong): tiros e carga do personagem */
  bool world;   /* glow_world: tiros dos inimigos, explosões e itens */
  bool aura;    /* charge_aura */
  bool trail;   /* dash_trail */
  bool light;   /* scene_light: a luz deles no cenário */
  bool scenery; /* glow_scenery: o cenário que brilha */
  bool depth;   /* depth: fundo distante desfocado */
  bool shadow;  /* x_shadow: a sombra do personagem */
} GlowOptions;

extern const char *const glow_level_values[]; /* terminam em NULL */
extern const char *const glow_level_labels[];
void glow_options_load(GlowOptions *g, const Options *o, const char *id);
/* Uma opção mudou; false: a chave não é daqui. */
bool glow_options_apply(GlowOptions *g, const Options *o, const char *key);
bool glow_options_any(const GlowOptions *g);
/* Para video_set_glow_strength. Sem o brilho dos tiros, a aura, o brilho dos
 * inimigos e o do cenário usam a força normal. */
float glow_options_strength(const GlowOptions *g);

/* O que é cada objeto. */
enum {
  GLOW_NONE,
  GLOW_SHOT,   /* tiro do personagem */
  GLOW_CHARGE, /* faíscas da carga */
  GLOW_ESHOT,  /* tiro de inimigo */
  GLOW_ITEM,
  GLOW_FX,     /* explosão, estouro */
  GLOW_PLAYER, /* o personagem (e a armadura em que está montado) */
  GLOW_KINDS
};
/* Brilha com a própria cor? */
bool glow_lit(const GlowOptions *g, int kind);
/* É uma luz: ilumina o cenário e projeta a sombra do personagem? */
bool glow_emits(const GlowOptions *g, int kind);

/* --- luzes ------------------------------------------------------------------ */

/* Os pixels de um objeto na imagem. */
typedef struct GlowSum {
  double sr, sg, sb, sw, cx, cy;
  int count;
  int x0, y0, x1, y1; /* caixa; x1 e y1 ficam de fora */
} GlowSum;

static inline void glow_sum_init(GlowSum *a, int w, int h) {
  *a = (GlowSum){0};
  a->x0 = w;
  a->y0 = h;
}
/* Média pesando os claros e saturados: o miolo branco do tiro não decide a
 * cor da luz. c: bytes R,G,B,A. */
static inline void glow_sum_add(GlowSum *a, int x, int y, uint32_t c) {
  float r = (float)(c & 0xFF) / 255.0f, g = (float)((c >> 8) & 0xFF) / 255.0f, b = (float)((c >> 16) & 0xFF) / 255.0f;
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
  if (x < a->x0) a->x0 = x;
  if (y < a->y0) a->y0 = y;
  if (x + 1 > a->x1) a->x1 = x + 1;
  if (y + 1 > a->y1) a->y1 = y + 1;
}
/* A cor da luz, com o canal maior em 1. */
void glow_sum_color(const GlowSum *a, float *r, float *g, float *b);
/* A força dela (0 a 1), pelo tamanho na tela. */
static inline float glow_sum_power(const GlowSum *a) { return fminf(1.0f, 0.4f + (float)a->count / 70.0f); }

/* Uma luz do cenário com essa cor e força. */
static inline VideoLight glow_light(float x, float y, float r, float g, float b, float power, float scale) {
  return (VideoLight){x, y, 22.0f + 40.0f * power, r, g, b, 0.85f * power * scale, 0};
}
/* Onde pôr mais uma luz de força power: a próxima vaga ou, com a lista cheia,
 * a da mais fraca. -1: não cabe. */
int glow_light_slot(const VideoLight *lights, int *n, float power);

/* Rastro: manchas pela linha das posições (px[1] em diante, da mais nova para
 * a mais velha), saindo de (hx, hy), mais finas e fracas para trás. */
#define GLOW_TRAIL_POINTS 7
#define GLOW_TRAIL_JUMP 48.0f /* mais que isso entre dois quadros: outro objeto na mesma vaga */
void glow_trail(const float *px, const float *py, int n, float hx, float hy, float r, float g, float b, float power);

/* Peso da luz no que não é cenário. */
#define GLOW_LIGHT_OBJ 0.85f
#define GLOW_LIGHT_EMITTER 0.25f /* quem emite recebe pouco, para não estourar */

/* --- sombra ------------------------------------------------------------------- */

/* Força da luz própria da sombra, quando a luz no cenário está desligada. */
#define GLOW_SHADOW_ONLY_POWER 0.6f
#define GLOW_SHADOW_ONLY_OBJ 0.35f

/* Junta as luzes em até VIDEO_MAX_SHADOWS fontes de sombra e escreve em cada
 * uma a fonte que a bloqueia. Já preenchidos em sh: caster e receiver. codes:
 * o mapa da imagem; owner[código]: o objeto dono (as partes de um objeto
 * contam como um; o principal é sempre um só). blocked[i]: a luz i faz
 * sombra. floor_y: os pés do principal. scale: a das luzes (glow_light). */
void glow_shadow(VideoShadow *sh, const uint8_t *codes, int w, int h, const uint32_t owner[256], VideoLight *lights,
                 const bool *blocked, int n, float floor_y, float scale);

/* --- profundidade ---------------------------------------------------------------- */

/* Cor da névoa: a média dos pixels do fundo distante (far[código]), puxada
 * aos poucos para não piscar quando a cena troca. Com pouco fundo na tela,
 * fica a anterior. */
typedef struct GlowHaze {
  bool valid;
  float c[3]; /* 0 a 1 */
} GlowHaze;
void glow_haze(GlowHaze *z, const uint32_t *img, const uint8_t *codes, const bool far[256], int w, int h);

/* --- rastro do dash ----------------------------------------------------------------- */

/* Imagens do personagem de alguns quadros atrás, paradas no mapa. */
typedef struct GlowStamps GlowStamps;
GlowStamps *glow_stamps_create(void);
void glow_stamps_clear(GlowStamps *s);
/* Guarda os pixels do personagem (is[código]) deste quadro: box é a caixa
 * deles na imagem de largura w; (mx, my): o ponto do mapa no canto dela. */
void glow_stamps_push(GlowStamps *s, long tick, const GlowSum *box, const uint32_t *img, const uint8_t *codes,
                      const bool is[256], int w, int mx, int my);
/* A imagem com o rastro atrás do personagem: uma cópia, ou a própria img se
 * não há rastro. left e right: tarja, onde ele não aparece. */
const uint32_t *glow_stamps_draw(GlowStamps *s, long tick, const uint32_t *img, const uint8_t *codes, const bool is[256],
                                 int w, int h, int mx, int my, int left, int right);

#endif

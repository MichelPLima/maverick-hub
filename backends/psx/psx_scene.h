/*
 * Imagens à parte da tela do jogo: a larga (widescreen), a do meio entre dois
 * quadros (120 fps) e, ao lado delas, o mapa que diz de quem é cada pixel
 * (aprimoramentos visuais).
 *
 * Cada comando de desenho que cai numa das duas telas que o jogo alterna na
 * VRAM também é feito, na mesma hora e com as mesmas texturas, nestas
 * imagens. A VRAM e o estado do console ficam iguais aos do original: nada
 * daqui entra no save state.
 *
 * O jogo diz, por ganchos, se as margens valem neste quadro, quanto cada
 * primitiva anda e desenha o cenário que falta nas margens.
 */
#ifndef MMX_BACKENDS_PSX_SCENE_H
#define MMX_BACKENDS_PSX_SCENE_H

#include "psx.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PSX_SCREEN_W 320
#define PSX_SCREEN_H 240
#define PSX_MARGIN_MAX 96

/* A imagem do meio pode parar em meio pixel. PSX_VIEW_MID arredonda essas
 * posições para baixo; as três seguintes, só desenhadas quando é preciso,
 * arredondam para cima na horizontal, na vertical e nas duas (a diferença para
 * PSX_VIEW_MID é a soma de PSX_HALF_X e PSX_HALF_Y). */
#define PSX_HALF_X 1
#define PSX_HALF_Y 2
enum { PSX_VIEW_FULL, PSX_VIEW_MID, PSX_VIEWS = PSX_VIEW_MID + 4 };

/* Onde o rasterizador desenha, em coordenadas da VRAM: o pixel (x, y) fica em
 * px[org + y * pitch + x]. */
typedef struct PsxTarget {
  uint16_t *px;
  int32_t org, pitch;
  int32_t x0, y0, x1, y1; /* recorte, inclusive */
  int32_t dx, dy;         /* deslocamento da primitiva */
  int32_t grow;           /* margem que o que cobre a tela toda também cobre */
  int32_t bar_l, bar_r;   /* desta margem, o que é tarja: não clareia */
  int32_t left, right;    /* bordas da tela original, para grow */
  uint8_t *marks;         /* mapa, do mesmo formato de px; NULL: sem ele */
  uint8_t mark;           /* código desta primitiva */
  uint8_t *halves;        /* mapa do meio pixel (PSX_HALF_*), do mesmo formato; NULL: sem ele */
  uint8_t half;           /* desta primitiva */
  /* As imagens de uma primitiva só diferem no deslocamento: ela é calculada uma
   * vez, no recorte que cobre todas, e cada pixel vai para as all_n em all. O
   * recorte e org de cada uma já estão nas coordenadas desta. */
  const struct PsxTarget *all;
  int all_n; /* 0: só esta */
  int32_t in_x0, in_y0, in_x1, in_y1; /* o recorte comum a todas */
} PsxTarget;

/* O quadro que começou a ser desenhado numa das telas. */
typedef struct PsxSceneFrame {
  bool wide;  /* as margens valem; senão ficam pretas */
  int halves; /* direções em que alguma coisa para em meio pixel na do meio */
} PsxSceneFrame;

/* Códigos do mapa: 0 é a tela limpa e os outros são do jogo. Um pixel
 * translúcido só troca o código de baixo se o dele tiver o bit PSX_MARK_SOLID
 * (uma luz translúcida é uma luz; uma névoa por cima não esconde ninguém). */
#define PSX_MARK_SOLID 0x80u

/* Quanto uma primitiva anda, e o código dela. */
typedef struct PsxPrimMove {
  int32_t x, y;         /* nas duas imagens */
  int32_t mid_x, mid_y; /* a mais, só na do meio, em meios pixels */
  uint8_t mark;
} PsxPrimMove;

typedef struct PsxSceneHooks {
  void (*begin)(Psx *p, int buf, PsxSceneFrame *f);
  /* Antes dos comandos de cada elo da lista de desenho (endereço na RAM). */
  void (*node)(Psx *p, int buf, uint32_t addr);
  void (*prim)(Psx *p, int buf, uint32_t addr, PsxPrimMove *m);
} PsxSceneHooks;

/* Liga (margem maior que 0, mid ou marks) ou desliga as imagens. marks: faz
 * também o mapa de códigos. */
void psx_scene_config(Psx *p, int margin, bool mid, bool marks, const PsxSceneHooks *hooks);
/* O estado do console foi trocado: as imagens não valem mais. */
void psx_scene_reset(Psx *p);
/* Muda a cada quadro novo que o jogo mostra. */
uint32_t psx_scene_serial(const Psx *p);
/* A tela mostrada agora (RGBA, sem espaço entre as linhas). view:
 * PSX_VIEW_FULL ou PSX_VIEW_MID. Com margem, a imagem tem sempre a mesma
 * largura quando o jogo está em 320 pixels. */
void psx_scene_image(const Psx *p, int view, uint32_t *out, int *w, int *h);
/* A do meio com o dobro da largura e da altura, no formato de
 * video_upload_detail: o alfa é 255 menos as direções em que o pixel está em
 * meio pixel. marks (opcional): o mapa de códigos no mesmo tamanho. false: nada
 * está em meio pixel, e PSX_VIEW_MID basta. */
bool psx_scene_detail(const Psx *p, uint32_t *out, uint8_t *marks);
/* O mapa de códigos da mesma imagem. false: ela veio direto da VRAM, sem mapa. */
bool psx_scene_marks(const Psx *p, int view, uint8_t *out);
/* A tela mostrada agora: 0 ou 1, ou -1 se não é nenhuma das duas. */
int psx_scene_shown(const Psx *p);

/* As margens valem no quadro que está sendo desenhado? */
bool psx_scene_wide(const Psx *p);
/* Do gancho node: tarja preta de l e r colunas nas beiras das imagens. O que
 * o jogo desenhar depois (o HUD) fica por cima. */
void psx_scene_bars(Psx *p, int l, int r);
/* A view está sendo desenhada neste quadro? */
bool psx_scene_drawing(const Psx *p, int view);
/* Um movimento de mid meios pixels (PsxPrimMove) em pixels da view: 0 na
 * PSX_VIEW_FULL. */
int psx_scene_mid_x(int view, int mid);
int psx_scene_mid_y(int view, int mid);
/* As direções em que os próximos psx_scene_sprite param em meio pixel. */
void psx_scene_set_half(Psx *p, int half);
/* Do gancho node: um quadrado de textura do cenário em (x, y) da tela; flip:
 * espelhado na horizontal. */
void psx_scene_sprite(Psx *p, int view, int x, int y, int size, uint32_t uv_clut, uint32_t mode, bool semi,
                      bool flip, uint8_t mark);

/* --- entre psx_gpu.c, psx_bus.c e psx_scene.c -------------------------------- */

int psx_scene_targets(Psx *p, PsxTarget out[PSX_VIEWS]);
void psx_scene_begin(Psx *p);
void psx_scene_node(Psx *p, uint32_t addr);
void psx_scene_fill(Psx *p, int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c);
void psx_scene_copied(Psx *p, int32_t x, int32_t y, int32_t w, int32_t h);
void psx_raster_sprite(const Psx *p, const PsxTarget *to, int32_t x, int32_t y, int32_t size, uint32_t uv_clut,
                       uint32_t mode, bool semi, bool flip);

#ifdef __cplusplus
}
#endif

#endif

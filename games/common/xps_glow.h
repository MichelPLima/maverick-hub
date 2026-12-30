/*
 * O que cada pixel da imagem do X4 e do X5 é, para os aprimoramentos visuais
 * (backends/psx/app/psx_glow.h): qual objeto, e se ele é luz; qual plano do
 * cenário, e se é um pedaço que brilha. Só observa: o jogo não muda.
 *
 * O que é luz em cada jogo está num XpsGlowGame (games/<jogo>/src/<jogo>_glow.c).
 */
#ifndef XPS_GLOW_H
#define XPS_GLOW_H

#include "app/psx_glow.h"
#include "psx.h"

/* Um tipo de objeto. sub: bits dos subtipos, dos 0 a 31. */
typedef struct XpsGlowType {
  uint8_t id;
  uint32_t sub;
} XpsGlowType;
#define XPS_GLOW_ALL 0xFFFFFFFFu
#define XPS_GLOW_END {255, 0} /* fim da lista */

/* Uma lista de objetos do jogo. kind (GLOW_*) vale para os tipos de types ou,
 * com except, para todos menos eles. Vale a primeira que servir; os que sobram
 * são objetos comuns. */
typedef struct XpsGlowPool {
  uint32_t at, count, size;
  uint8_t kind;
  bool except;
  const XpsGlowType *types;
} XpsGlowPool;

/* Paletas do cenário que são luz: lava, lâmpadas, janelas, letreiros. */
typedef struct XpsGlowScenery {
  uint8_t stage, area, layer;
  uint16_t clut, clut_end; /* a partir de XpsGlowGame.clut; a última também vale */
  PsxGlowScenery light;
} XpsGlowScenery;

typedef struct XpsGlowGame {
  uint32_t engine;  /* engine_obj */
  uint8_t playing;  /* estado dele com a fase em andamento */
  uint32_t player, ride[2];
  const XpsGlowPool *pools;
  int pool_count;
  const XpsGlowScenery *scenery;
  int scenery_count;
  uint16_t clut;
  /* Por fase e trecho, as camadas 1 e 2 (bits 1 e 2) que andam junto com a
   * primeira: são o mesmo plano, e não o fundo distante. */
  const uint8_t (*near_layers)[2];
  int stages;
} XpsGlowGame;

void xps_glow_set(const XpsGlowGame *game); /* antes de o jogo começar */

/* A montagem da tela buf acabou e o desenho dela vai começar. */
void xps_glow_begin(const Psx *p, int buf);
/* Os códigos dela. key: endereço do objeto << 8 | tipo; clut: a paleta. */
uint8_t xps_glow_object(const Psx *p, int buf, uint32_t key);
uint8_t xps_glow_tile(int buf, uint32_t layer, int front, uint16_t clut);
/* PsxGlowGame.info */
void xps_glow_info(const Psx *p, PsxGlowInfo *out);

#endif

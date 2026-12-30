/*
 * O que as imagens à parte (backends/psx/psx_scene.h) precisam saber do X4 e
 * do X5: de quem é cada primitiva, quanto ela andou desde o quadro anterior e
 * o cenário que falta nas margens. Só observa: o jogo não muda.
 */
#ifndef XPS_VIEW_H
#define XPS_VIEW_H

#include "xps.h"

/* Põe os ganchos na tabela de blocos do console. */
void xps_view_install(PsxBlockFn *table, const XpsGame *game);
/* Margem de cada lado (0: tela original), quadro do meio e mapa de códigos. */
void xps_view_set(Psx *p, int margin, bool mid, bool marks);
void xps_view_set_hud_edge(bool edge);
void xps_view_set_bars(bool bars);
/* As anotações do quadro em andamento acompanham o estado do console: sem elas
 * (side NULL), o quadro seguinte sai sem as margens. */
size_t xps_view_side_size(void);
void xps_view_side_save(uint8_t *side);
void xps_view_after_load(Psx *p, const uint8_t *side);
/* Testes: quadrados do cenário conferidos contra os do jogo, e diferentes. */
void xps_view_check(const Psx *p, long *tiles, long *wrong);

#endif

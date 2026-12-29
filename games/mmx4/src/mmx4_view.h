/*
 * O que as imagens à parte (backends/psx/psx_scene.h) precisam saber do X4:
 * de quem é cada primitiva, quanto ela andou desde o quadro anterior e o
 * cenário que falta nas margens. Só observa: o jogo não muda.
 */
#ifndef MMX4_VIEW_H
#define MMX4_VIEW_H

#include "psx.h"

/* Põe os ganchos na tabela de blocos do console. */
void mmx4_view_install(PsxBlockFn *table);
/* Margem de cada lado (0: tela original), quadro do meio e mapa de códigos
 * (mmx4_glow.h). */
void mmx4_view_set(Psx *p, int margin, bool mid, bool marks);
void mmx4_view_set_hud_edge(bool edge);
void mmx4_view_set_bars(bool bars);
/* As anotações do quadro em andamento acompanham o estado do console: sem elas
 * (side NULL), o quadro seguinte sai sem as margens. */
size_t mmx4_view_side_size(void);
void mmx4_view_side_save(uint8_t *side);
void mmx4_view_after_load(Psx *p, const uint8_t *side);
/* Testes: quadrados do cenário conferidos contra os do jogo, e diferentes. */
void mmx4_view_check(const Psx *p, long *tiles, long *wrong);

#endif

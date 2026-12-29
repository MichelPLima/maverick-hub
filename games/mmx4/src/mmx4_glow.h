/*
 * O que cada pixel da imagem do X4 é, para os aprimoramentos visuais
 * (backends/psx/app/psx_glow.h): qual objeto, e se ele é luz; qual plano do
 * cenário, e se é um pedaço que brilha. Só observa: o jogo não muda.
 */
#ifndef MMX4_GLOW_H
#define MMX4_GLOW_H

#include "app/psx_glow.h"
#include "psx.h"

/* A montagem da tela buf acabou e o desenho dela vai começar. */
void mmx4_glow_begin(const Psx *p, int buf);
/* Os códigos dela. key: endereço do objeto << 8 | tipo; clut: a paleta. */
uint8_t mmx4_glow_object(const Psx *p, int buf, uint32_t key);
uint8_t mmx4_glow_tile(int buf, uint32_t layer, int front, uint16_t clut);

extern const PsxGlowGame g_mmx4_glow;

#endif

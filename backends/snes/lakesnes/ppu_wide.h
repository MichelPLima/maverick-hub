/*
 * Widescreen no fork do PPU do LakeSnes (backends/snes/lakesnes/ppu.c).
 *
 * Com extra > 0, cada linha também é desenhada de x = -extra a 256 + extra - 1
 * numa imagem à parte. A imagem de 256 pixels e o estado da PPU não mudam.
 */
#ifndef MMX_PPU_WIDE_H
#define MMX_PPU_WIDE_H

#include <stdint.h>

#define PPU_WIDE_MAX_EXTRA 96
#define PPU_WIDE_MAX_WIDTH (256 + 2 * PPU_WIDE_MAX_EXTRA)

/* Pixels a mais de cada lado (0 a PPU_WIDE_MAX_EXTRA). Vale a partir do
 * próximo quadro. */
void ppu_wide_set_extra(int extra);
int ppu_wide_get_extra(void);

/* Preenchimento do vazio: com on, a cada quadro, em cada plano de fundo
 * ligado, as colunas da margem em que ele não tem tile (tile 0 em todas as
 * linhas: o mapa acabou) são desenhadas com o espelho do cenário ao lado
 * nesse plano, em faixas de 16 pixels. Quem liga decide onde isso é seguro
 * (no X1, só em sala com a câmera travada: numa fase que rola, uma coluna de
 * buraco também pode não ter tile). */
#include <stdbool.h>
void ppu_wide_set_fill(bool on);
/* Onde o vazio do plano layer começou no último quadro desenhado, em x da
 * tela: left < -extra e right >= 256 + extra quando não há. */
void ppu_wide_fill_edges(int layer, int *left, int *right);

/* Rolagem horizontal do BG layer (0-3) na primeira linha do último quadro
 * desenhado. */
int ppu_wide_frame_scroll(int layer);

/* Imagem larga do último quadro, em bytes R,G,B,A, com PPU_WIDE_MAX_WIDTH
 * pixels por linha. width = 256 + 2 * extra do quadro. */
const uint32_t *ppu_wide_image(int *width, int *height);

/* Sprites (entradas 0-127 do OAM, um bit cada: mask[i / 8] bit i % 8) que
 * passam por cima da tarja de ppu_wide_apply_mask. NULL limpa. Vale a partir
 * do próximo quadro desenhado. */
void ppu_wide_set_keep(const uint8_t mask[16]);
/* Pinta de preto as left colunas da esquerda e as right da direita da imagem
 * larga do último quadro desenhado (já copiada para image, stride pixels por
 * linha), menos os pixels de sprites marcados em ppu_wide_set_keep. */
void ppu_wide_apply_mask(uint32_t *image, int stride, int left, int right);

/* 120 fps: grava os registradores de cada linha e o OAM de cada quadro. */
#include <stdbool.h>
struct Ppu;
void ppu_interp_set_enabled(bool on);
/* Desenha numa cópia da PPU o quadro entre o anterior (t = 0) e o último
 * (t = 1), com a rolagem e os sprites interpolados. Devolve a cópia (a imagem
 * fica no pixelBuffer dela e, com widescreen, em ppu_wide_image) ou NULL se
 * ainda não há dois quadros gravados. */
struct Ppu *ppu_interp_render(struct Ppu *ppu, float t);

#endif

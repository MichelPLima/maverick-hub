/*
 * Um quadro do SNES para a camada de apresentação do hub.
 *
 * Substitui snesrecomp_realframe_begin/end: roda o quadro no LakeSnes (com os
 * ganchos do modo timed, que ficam dentro da CPU), e entrega a imagem em
 * RGBA e as amostras do DSP na taxa nativa (32.040 Hz), sem a reamostragem
 * por vizinho mais próximo do snesrecomp. Quem apresenta é o core
 * (core/video, core/audio).
 */
#ifndef MMX_BACKENDS_SNES_FRAME_H
#define MMX_BACKENDS_SNES_FRAME_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SNES_DSP_RATE 32040.0
/* Quadros por segundo do SNES NTSC: 21.477.272 Hz / (1364 x 262). */
#define SNES_FRAME_RATE 60.0988

/* Botões da porta 1 para o próximo quadro (bit i = botão i do LakeSnes). */
void snes_frame_set_buttons(uint16_t held);

/* Roda um quadro e extrai a imagem e o áudio. */
void snes_frame_run(void);

/* Widescreen: pixels a mais de cada lado da imagem (0 = desligado, até
 * PPU_WIDE_MAX_EXTRA = 96). Vale a partir do próximo quadro. */
void snes_frame_set_wide(int extra);

/* 120 fps: liga a gravação de cada linha na PPU. Depois de dois quadros,
 * snes_frame_interp devolve a imagem entre o penúltimo (t = 0) e o último
 * (t = 1), com rolagem e sprites interpolados; NULL se ainda não dá. */
void snes_frame_set_interp(bool on);
const uint32_t *snes_frame_interp(float t, int *w, int *h);

/* Widescreen: pinta de preto left pixels da margem esquerda e right da
 * direita da imagem do último quadro (e dos quadros intermediários de 120 fps
 * até a próxima chamada), menos os sprites marcados em ppu_wide_set_keep.
 * Depois da tarja roda o desenho de snes_frame_set_overlay. */
void snes_frame_mask_wide(int left, int right);

/* Desenho por cima da imagem larga (widescreen), depois da tarja: roda em
 * snes_frame_mask_wide e em cada quadro intermediário de 120 fps. image tem
 * width x height pixels RGBA (bytes R,G,B,A), com stride = width; brightness
 * é o brilho mestre da PPU no fim do quadro (0 a 15; 0 com a tela apagada),
 * para o desenho acompanhar os fades do jogo. NULL desliga. */
typedef void (*SnesImageOverlay)(uint32_t *image, int width, int height, int brightness, void *user);
void snes_frame_set_overlay(SnesImageOverlay fn, void *user);

/* Imagem do último quadro: RGBA (bytes R,G,B,A), 256 de largura (ou
 * 256 + 2 * extra com widescreen) e 224 ou 239 de altura (overscan). */
const uint32_t *snes_frame_image(int *w, int *h);

/* Amostras novas do DSP desde o quadro anterior (estéreo intercalado). */
const int16_t *snes_frame_audio(int *frames);

/* Repassa o quadro ao platform do snesrecomp em modo headless, para o
 * --record dele continuar funcionando. Custa uma cópia de 1 MB por quadro. */
void snes_frame_present_to_platform(void);

/* Ganchos em volta da imagem do quadro: before_render roda quando o vblank
 * termina (o NMI do jogo já mandou OAM e VRAM, nenhuma linha foi desenhada) e
 * after_render quando o vblank seguinte começa, antes do NMI. Servem para
 * mexer no que a PPU desenha (ex.: esconder a HUD original) e desfazer em
 * seguida, sem que o jogo perceba. NULL desliga. */
typedef void (*SnesFrameHook)(void *user);
void snes_frame_set_render_hooks(SnesFrameHook before_render, SnesFrameHook after_render, void *user);

/* Tabela alta do OAM da PPU: 32 bytes, 2 bits por entrada (bit 8 do x e
 * tamanho). */
uint8_t *snes_frame_high_oam(void);

/* OAM da PPU: 256 palavras (entrada i = palavras 2i e 2i+1: x, y, tile,
 * atributos), sem a tabela alta. */
uint16_t *snes_frame_oam(void);

/* WRAM do console (128 KiB), para os módulos dos jogos lerem o estado. */
uint8_t *snes_frame_wram(void);

/* Grava a imagem do último quadro em PNG. */
bool snes_frame_write_png(const char *path);

/* Grava qualquer imagem RGBA (bytes R,G,B,A) em PNG. */
bool snes_write_png(const char *path, const void *rgba, int w, int h);

#ifdef __cplusplus
}
#endif

#endif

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
 * snes_frame_interp_begin prepara a imagem entre o penúltimo (t = 0) e o último
 * (t = 1), com rolagem e sprites interpolados, e devolve em quantas passadas
 * ela é desenhada (0: ainda não dá). */
void snes_frame_set_interp(bool on);
int snes_frame_interp_begin(float t);
/* A passada pass (0 a passadas - 1), com os mapas dela em snes_frame_interp_glow,
 * _layers e _colors. A última é a imagem do meio com as posições arredondadas
 * para baixo, e basta quando a passada é uma só. As outras existem quando
 * alguma coisa para em meio pixel, e arredondam para cima. */
const uint32_t *snes_frame_interp_pass(int pass, int *w, int *h);
/* Dentro da passada: quantos pixels somar à posição de algo que andou moved
 * pixels desde o quadro anterior, na horizontal e na vertical. */
int snes_frame_interp_shift_x(int moved);
int snes_frame_interp_shift_y(int moved);
/* Guarda a imagem da passada (depois de desenhar o que for por cima dela). */
void snes_frame_interp_keep(int pass, const uint32_t *image);
/* Com todas as passadas guardadas: a imagem do meio com o dobro da largura e da
 * altura, em que o meio pixel aparece, no formato de video_upload_detail (o
 * alfa é 255 menos as direções em que o pixel está em meio pixel). layers e
 * colors: os mapas dela, NULL com as camadas desligadas. NULL: a passada foi
 * uma só. */
const uint32_t *snes_frame_interp_detail(const uint8_t **layers, const uint8_t **colors);

/* Widescreen: pinta de preto left pixels da margem esquerda e right da
 * direita da imagem do último quadro (e dos quadros intermediários de 120 fps
 * até a próxima chamada), menos os sprites marcados em ppu_wide_set_keep.
 * Depois da tarja roda o desenho de snes_frame_set_overlay. */
void snes_frame_mask_wide(int left, int right);
/* A tarja pedida por último em snes_frame_mask_wide (0 sem widescreen). */
void snes_frame_wide_mask(int *left, int *right);

/* Desenho por cima da imagem larga (widescreen), depois da tarja: roda em
 * snes_frame_mask_wide e em cada quadro intermediário de 120 fps. image tem
 * width x height pixels RGBA (bytes R,G,B,A), com stride = width; brightness
 * é o brilho mestre da PPU no fim do quadro (0 a 15; 0 com a tela apagada),
 * para o desenho acompanhar os fades do jogo. NULL desliga. */
typedef void (*SnesImageOverlay)(uint32_t *image, int width, int height, int brightness, void *user);
void snes_frame_set_overlay(SnesImageOverlay fn, void *user);
/* Chamado de dentro do desenho por cima: a área (em pixels da imagem) deixa
 * de ser do jogo nos mapas do brilho e das camadas (SNES_LAYER_NONE, cor 0),
 * como a tarja, para os efeitos (profundidade, luz, brilho) não mexerem no
 * desenho. Fora do desenho por cima não faz nada. */
void snes_frame_overlay_claim(int x, int y, int w, int h);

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
/* Cada melhoria usa a sua vaga (0 a SNES_FRAME_HOOK_SLOTS - 1); as vagas
 * rodam em ordem crescente. */
#define SNES_FRAME_HOOK_SLOTS 4
#define SNES_FRAME_HOOK_GLOW 0 /* brilho: lê o OAM antes de quem mexe nele */
#define SNES_FRAME_HOOK_WIDE 1 /* widescreen: HUD nas bordas */
#define SNES_FRAME_HOOK_MOTION 2 /* 120 fps: movimento dos sprites dado pelo jogo */
void snes_frame_set_render_hooks(int slot, SnesFrameHook before_render, SnesFrameHook after_render, void *user);

/* Brilho (aprimoramentos visuais): com on, a PPU marca por pixel os sprites
 * de snes_frame_set_glow_sprites (entradas 0-127 do OAM, um bit cada). O mapa
 * acompanha cada imagem: snes_frame_glow para a do último quadro e
 * snes_frame_interp_glow para a de snes_frame_interp_pass. Um byte por pixel (a
 * entrada do OAM + 1 se é de um sprite marcado, 0 se não), stride = largura da imagem; a tarja do widescreen zera
 * o mapa nas colunas cobertas. NULL com o brilho desligado. */
void snes_frame_set_glow(bool on);
void snes_frame_set_glow_sprites(const uint8_t mask[16]);
const uint8_t *snes_frame_glow(void);
const uint8_t *snes_frame_interp_glow(void);

/* Camadas (luz no cenário): com on, um mapa por imagem diz de onde veio cada
 * pixel: 0 fundo (backdrop), 1 a 4 os planos BG1 a BG4 (| 0x40 com o bit de
 * prioridade do tile), 0x80 | entrada do
 * OAM para sprites, SNES_LAYER_NONE na tarja do widescreen. Um byte por
 * pixel, stride = largura da imagem. snes_frame_layers é o da imagem do
 * último quadro e snes_frame_interp_layers o da de snes_frame_interp_pass. NULL
 * desligado. */
#define SNES_LAYER_NONE 5
/* Sprites sem limite (on = false): a PPU desenha todos os sprites de cada
 * linha, e não só os 32 primeiros (34 tiles). O jogo lê as mesmas flags. */
void snes_frame_set_sprite_limit(bool on);
/* Avanço rápido: roda os quadros sem desenhar a imagem. */
void snes_frame_set_skip(bool on);
void snes_frame_set_layers(bool on);
const uint8_t *snes_frame_layers(void);
const uint8_t *snes_frame_interp_layers(void);
/* Junto com as camadas: o índice da CGRAM de cada pixel (0 no fundo e na
 * tarja), mesmo formato. */
const uint8_t *snes_frame_colors(void);
const uint8_t *snes_frame_interp_colors(void);

/* Matemática de cor da PPU no fim do último quadro (como ela estava ao
 * desenhar as últimas linhas). fixed_only: a conta é com a cor fixa (subtela
 * vazia ou $2130 sem a subtela). always: a janela de cor não limita a conta
 * nem apaga a tela principal. layer: BG1 a BG4, sprites e fundo. */
typedef struct SnesColorMath {
  bool subtract, half, fixed_only, always;
  uint8_t fixed[3]; /* 0 a 31 */
  bool layer[6];
  uint8_t brightness; /* 0 a 15 (0 com a tela apagada) */
} SnesColorMath;
bool snes_frame_color_math(SnesColorMath *m);
/* CGRAM da PPU: 256 cores BGR555. */
const uint16_t *snes_frame_cgram(void);

/* Tabela alta do OAM da PPU: 32 bytes, 2 bits por entrada (bit 8 do x e
 * tamanho). */
uint8_t *snes_frame_high_oam(void);

/* OAM da PPU: 256 palavras (entrada i = palavras 2i e 2i+1: x, y, tile,
 * atributos), sem a tabela alta. */
uint16_t *snes_frame_oam(void);

/* VRAM da PPU, 64 KiB (só leitura), e a ROM carregada, sem header: para as
 * melhorias desenharem com os gráficos do próprio jogo. */
const uint8_t *snes_frame_vram(void);
const uint8_t *snes_frame_rom(uint32_t *size);

/* WRAM do console (128 KiB), para os módulos dos jogos lerem o estado. */
uint8_t *snes_frame_wram(void);
/* Tamanho do mapa do BG layer (0-3) na PPU, agora: 256 ou 512 pixels. */
int snes_frame_bg_width(int layer);
/* Brilho mestre no fim do último quadro, 0 a 15 (0 com a tela apagada). */
int snes_frame_brightness(void);
int snes_frame_bg_height(int layer);

/* Grava a imagem do último quadro em PNG. */
bool snes_frame_write_png(const char *path);

#ifdef __cplusplus
}
#endif

#endif

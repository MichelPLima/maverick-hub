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
/* O mesmo, por lado: left nas colunas da margem esquerda, right nas da
 * direita (ppu_wide_set_fill liga ou desliga os dois). */
void ppu_wide_set_fill_sides(bool left, bool right);
/* Onde o vazio pode começar, em x da tela de 256: à esquerda, só colunas que
 * acabam até left + 8; à direita, só a partir de right - 8 (o limite da
 * câmera, para um buraco entre a beira da tela e o limite não virar
 * espelho). ppu_wide_set_fill e ppu_wide_set_fill_sides voltam ao padrão
 * (0 e 256, a beira da tela). */
void ppu_wide_set_fill_limits(int left, int right);
/* Beiras do mapa: com on, no plano layer (0-3), o que fica antes do x start
 * do mapa (e depois do x end, se end >= 0) é desenhado com o espelho do lado
 * de dentro (a imagem refletida na beira, sem faixas), em vez do resto do
 * tilemap. cam é a câmera do jogo para esse plano (x do mapa na beira
 * esquerda da tela de 256), usada só para os bits de cima da rolagem de 10
 * bits. Um plano ligado depois de outro (de número maior) não passa das
 * beiras do primeiro. Vale a partir do próximo quadro. */
void ppu_wide_set_map_edges(int layer, bool on, int cam, int start, int end);
/* As beiras do plano layer mudam no meio da tela: das linhas que mostram o y do
 * mapa em diante (y de 0 a 1023, como a rolagem) valem start e end. Para um
 * mapa de telas de 256 px em que só uma das duas linhas de telas visíveis
 * acaba. y < 0 desliga. Vale a partir do próximo quadro. */
void ppu_wide_set_map_edge_split(int layer, int y, int start, int end);
/* Salto do espelho das beiras do mapa no plano layer: o reflexo na beira
 * esquerda (start) lê a partir de left px para dentro dela, e o da direita
 * (end), right px para dentro, pulando o que fica junto da beira (a folha
 * da porta da sala do chefe, que refletida parecia uma porta dobrada). 0 é
 * o espelho exato. Vale a partir do próximo quadro. */
void ppu_wide_set_map_edge_skip(int layer, int left, int right);
/* Largura do espelho das beiras do mapa no plano layer: com px > 0 ele repete
 * só os px pixels junto da beira (uma parede continua parede), em vez de
 * refletir a sala. 0 é a imagem inteira. Vale a partir do próximo quadro. */
void ppu_wide_set_map_edge_period(int layer, int px);
/* Planos escondidos nas margens (bit i = BG i + 1): fora da tela de 256 o
 * plano não é desenhado. A tela de 256 não muda. Vale a partir da próxima
 * linha desenhada. */
void ppu_wide_set_margin_hide(uint8_t layers);
/* Faixa do tilemap (x0 a x1 - 1, de 0 a 511) do plano layer que pode aparecer
 * nas margens, para um chefe desenhado no plano de fundo: em volta dele não
 * aparece nada, nem espelho. x1 <= x0 desliga. A tela de 256 não muda. Vale a
 * partir da próxima linha desenhada. */
void ppu_wide_set_margin_range(int layer, int x0, int x1);
/* Janelas nas margens: sem mais nada, a margem copia o que a janela faz na
 * beira do 4:3. Quando o jogo cortou a janela em 0-255 e se sabe onde ela
 * acabaria (o facho de luz do X2 e do X3), lines dá, por linha da tela (0 a
 * count - 1), os valores que o jogo pôs nos registradores (reg_left e
 * reg_right) e os sem corte. Vale na margem, nas linhas em que a janela window
 * (0 ou 1) está com os mesmos valores nos registradores. lines precisa
 * continuar válido até a próxima chamada; NULL desliga. */
typedef struct PpuWideWindow {
  uint8_t reg_left, reg_right;
  int16_t left, right; /* left > right: fechada */
} PpuWideWindow;
void ppu_wide_set_window_lines(int window, const PpuWideWindow *lines, int count);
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

/* Brilho (aprimoramentos visuais): com on, cada pixel da tela principal que
 * vem de um sprite marcado em ppu_glow_set_sprites (entradas 0-127 do OAM, um
 * bit cada, como em ppu_wide_set_keep) fica marcado num mapa à parte. Vale a
 * partir da próxima linha desenhada. */
void ppu_glow_set_enabled(bool on);
void ppu_glow_set_sprites(const uint8_t mask[16]);
/* Mapa do último quadro desenhado (ou do quadro intermediário de 120 fps, se
 * foi o último): um byte por pixel, a entrada do OAM + 1 (1 a 128) se o
 * pixel é de um sprite marcado, 0 se não, com
 * PPU_WIDE_MAX_WIDTH bytes por linha e a mesma largura e altura de
 * ppu_wide_image (256 sem widescreen). NULL com o brilho desligado. */
const uint8_t *ppu_glow_map(int *width, int *height);

/* Camadas (luz no cenário): com on, cada pixel da tela principal guarda de
 * onde veio num mapa à parte, com o formato do de ppu_glow_map: 0 fundo
 * (backdrop) ou nada, 1 a 4 os planos BG1 a BG4 (| 0x40 se o tile tem o bit
 * de prioridade), 0x80 | entrada do OAM (0 a 127) para sprites. Vale também para o quadro intermediário de 120 fps (o
 * mapa é o do último desenho). NULL desligado. */
void ppu_layers_set_enabled(bool on);
const uint8_t *ppu_layer_map(int *width, int *height);
/* Junto com o das camadas: o índice da CGRAM de cada pixel (a cor da paleta
 * que ele usou; 0 no fundo e com cor direta). */
const uint8_t *ppu_color_map(int *width, int *height);

/* Sprites sem limite: com false, cada linha desenha todos os sprites que a
 * tocam (o original para em 32 sprites e 34 tiles de 8 pixels). As flags de
 * excesso que o jogo lê em $213E seguem as do original. Padrão true. */
void ppu_sprite_limit_set(bool on);
/* Avanço rápido: não desenha as linhas (a imagem fica como estava). O jogo lê
 * as mesmas flags. */
void ppu_skip_set(bool on);

/* true (padrão): cada linha é decodificada de uma vez. false: o caminho
 * original, pixel a pixel. A imagem é a mesma; serve de referência no teste. */
void ppu_fast_set(bool on);

/* 120 fps: grava os registradores de cada linha e o OAM de cada quadro. */
#include <stdbool.h>
struct Ppu;
void ppu_interp_set_enabled(bool on);
/* Prepara o quadro entre o anterior (t = 0) e o último (t = 1), com a rolagem
 * e os sprites interpolados. Devolve em que direções alguma coisa para em meio
 * pixel (PPU_INTERP_HALF_X | PPU_INTERP_HALF_Y; 0: tudo em pixel inteiro), ou -1
 * se ainda não há dois quadros gravados. */
#define PPU_INTERP_HALF_X 1
#define PPU_INTERP_HALF_Y 2
int ppu_interp_begin(float t);
/* Desenha o quadro preparado numa cópia da PPU e a devolve (a imagem fica no
 * pixelBuffer dela e, com widescreen, em ppu_wide_image). up: as direções em
 * que as posições de meio pixel vão para cima (o resto vai para baixo). Só saem
 * as linhas em que ppu_interp_row tem todas as direções de up: nas outras a
 * imagem é a da passada sem a direção que falta. */
struct Ppu *ppu_interp_pass(struct Ppu *ppu, int up);
/* Da linha row (0 a 238) do quadro preparado, por código do mapa das camadas
 * (ppu_layer_map): as direções em que o pixel dele está em meio pixel. */
const uint8_t *ppu_interp_phase(int row);
/* As direções em que alguma coisa da linha row pode estar em meio pixel. */
int ppu_interp_row(int row);
/* O mapa das camadas da última passada, mesmo com ele desligado. */
const uint8_t *ppu_interp_layer_map(void);
/* Quanto cada entrada do OAM do quadro que vai ser desenhado andou na tela
 * desde o quadro anterior (motion[i] = {dx, dy}), para as entradas com o bit
 * em valid. Chamar entre o fim do vblank e a primeira linha; vale só para
 * esse quadro. Entradas sem o bit seguem o casamento pelo desenho. NULL
 * apaga. */
void ppu_interp_set_motion(const int16_t motion[128][2], const uint8_t valid[16]);

#endif

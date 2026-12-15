/*
 * Vídeo do hub: desenha a imagem do jogo com o filtro escolhido e, por cima,
 * as camadas do core (HUD, menus). Usa o contexto OpenGL criado pelo host
 * (core/host), em OpenGL 3.3 core ou OpenGL ES 3.0.
 *
 * Ordem por quadro: video_upload_game (quando há imagem nova), video_begin,
 * desenho das camadas (video_fill_rect, video_draw_text...), video_end. O host
 * troca os buffers depois.
 *
 * Coordenadas das camadas: pixels do framebuffer da janela, origem no canto
 * superior esquerdo. video_game_rect diz onde o jogo foi desenhado.
 */
#ifndef MMX_CORE_VIDEO_H
#define MMX_CORE_VIDEO_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum VideoFilter {
  VIDEO_FILTER_NEAREST,   /* pixels duros (o original) */
  VIDEO_FILTER_SHARP,     /* pixels nítidos, com a borda suavizada */
  VIDEO_FILTER_SCANLINES, /* linhas de varredura */
  VIDEO_FILTER_CRT,       /* máscara de fósforo, linhas, curvatura */
  VIDEO_FILTER_COUNT
} VideoFilter;

typedef enum VideoAspect {
  VIDEO_ASPECT_SQUARE,  /* pixel quadrado (8:7 na largura original) */
  VIDEO_ASPECT_TV,      /* pixel 8:7 mais largo, como numa TV (4:3 na largura original) */
  VIDEO_ASPECT_STRETCH, /* ocupa a janela toda */
  VIDEO_ASPECT_COUNT
} VideoAspect;

typedef struct VideoSettings {
  VideoFilter filter;
  VideoAspect aspect;
  bool integer_scale; /* altura em múltiplo inteiro da original */
  bool curvature;     /* só no CRT */
} VideoSettings;

/* Nomes usados no arquivo de opções, na ordem dos enums (terminam em NULL). */
extern const char *const video_filter_names[];
extern const char *const video_aspect_names[];

/* gles: o contexto é OpenGL ES 3.0 (muda o cabeçalho dos shaders). */
bool video_init(bool gles);
void video_shutdown(void);

void video_set_settings(const VideoSettings *s);
const VideoSettings *video_settings(void);

/* Imagem do jogo, em bytes R,G,B,A. pitch em pixels. A largura pode mudar de
 * um quadro para outro (widescreen). */
void video_upload_game(const uint32_t *rgba, int w, int h, int pitch);

/* Limpa a tela e desenha o jogo no framebuffer de fb_w x fb_h pixels. */
void video_begin(int fb_w, int fb_h);
/* Desenha o que foi acumulado nas camadas. */
void video_end(void);

/* Onde o jogo ficou no último video_begin, em pixels do framebuffer, e
 * quantos pixels da janela vale um pixel do jogo em cada eixo. */
void video_game_rect(float *x, float *y, float *w, float *h, float *sx, float *sy);

/* Camadas. rgba em 0xRRGGBBAA. */
void video_fill_rect(float x, float y, float w, float h, uint32_t rgba);
/* Retângulo com degradê vertical (cima, baixo). */
void video_fill_rect_v(float x, float y, float w, float h, uint32_t top, uint32_t bottom);
/* Texto com a fonte embutida (core/video/font). scale: pixels por pixel da
 * fonte. Devolve a largura desenhada. '\n' quebra a linha. */
float video_draw_text(float x, float y, float scale, uint32_t rgba, const char *text);
float video_text_width(float scale, const char *text);
float video_font_height(float scale);

/* Texto com efeitos, para títulos e telas do hub. As cores do corpo vão em
 * duas faixas: stops[0] -> stops[1] na metade de cima e stops[2] -> stops[3]
 * na de baixo (stops[1] diferente de stops[2] faz o "horizonte" do cromado).
 * outline e shadow em 0 = sem. Contorno e sombra valem um pixel da fonte. */
typedef struct TextStyle {
  uint32_t stops[4];
  uint32_t outline;
  uint32_t shadow;
  bool bold;  /* traço um pixel da fonte mais largo (avanço também) */
  bool upper; /* caixa alta, acentos incluídos */
  bool heavy; /* fonte pesada (font_heavy): 8 linhas, traço duplo, só caixa alta */
} TextStyle;

float video_draw_text_styled(float x, float y, float scale, const TextStyle *st, const char *text);
float video_text_width_styled(float scale, const TextStyle *st, const char *text);
/* Altura das maiúsculas do estilo, em pixels (7 ou 8 pixels da fonte). */
float video_text_cap_height(float scale, const TextStyle *st);

/* Imagens pequenas das camadas (ícones, retratos da HUD), em bytes R,G,B,A,
 * desenhadas com pixels duros. Devolve um número (>= 0) ou -1. */
int video_image_create(const uint32_t *rgba, int w, int h);
/* tint multiplica as cores (0xFFFFFFFF = como está). */
void video_draw_image(int image, float x, float y, float w, float h, uint32_t tint);

/* Lê a imagem do jogo (a última enviada) para gravar uma captura. Devolve um
 * ponteiro interno, válido até o próximo upload. */
const uint32_t *video_game_pixels(int *w, int *h);

/* Lê o framebuffer inteiro (depois de video_end) em RGBA, de cima para baixo.
 * rgba precisa de fb_w * fb_h * 4 bytes. */
bool video_read_screen(uint8_t *rgba, int fb_w, int fb_h);

#ifdef __cplusplus
}
#endif

#endif

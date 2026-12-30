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
  VIDEO_FILTER_SMOOTH,    /* bordas em degrau viram diagonais (k_fs_smooth) */
  VIDEO_FILTER_COUNT
} VideoFilter;

typedef enum VideoAspect {
  VIDEO_ASPECT_SQUARE,  /* pixel quadrado (8:7 na largura original) */
  VIDEO_ASPECT_TV,      /* pixel 8:7 mais largo, como numa TV (4:3 na largura original) */
  VIDEO_ASPECT_STRETCH, /* ocupa a janela toda */
  VIDEO_ASPECT_COUNT
} VideoAspect;

/* Ajuste de cor da imagem do jogo. */
typedef enum VideoColor {
  VIDEO_COLOR_ORIGINAL, /* as cores do jogo (padrão) */
  VIDEO_COLOR_TV,       /* meios-tons mais escuros, como numa TV de tubo */
  VIDEO_COLOR_VIVID,    /* saturação e contraste maiores */
  VIDEO_COLOR_COUNT
} VideoColor;

typedef struct VideoSettings {
  VideoFilter filter;
  VideoColor color;
  VideoAspect aspect;
  bool integer_scale; /* altura em múltiplo inteiro da original */
  bool curvature;     /* só no CRT */
} VideoSettings;

/* Nomes usados no arquivo de opções, na ordem dos enums (terminam em NULL). */
extern const char *const video_filter_names[];
extern const char *const video_aspect_names[];
extern const char *const video_color_names[];

/* gles: o contexto é OpenGL ES 3.0 (muda o cabeçalho dos shaders). */
bool video_init(bool gles);
void video_shutdown(void);

void video_set_settings(const VideoSettings *s);
const VideoSettings *video_settings(void);

/* Imagem do jogo, em bytes R,G,B,A. pitch em pixels. A largura pode mudar de
 * um quadro para outro (widescreen). */
void video_upload_game(const uint32_t *rgba, int w, int h, int pitch);
/* 120 fps, depois de video_upload_game e antes da luz: a mesma imagem com o
 * dobro da largura e da altura, sem espaço entre as linhas, em que parte dela
 * está deslocada de meio pixel do jogo. O alfa de cada pixel é 255 menos as
 * direções em que o que está nele se deslocou (1 na horizontal, 2 na vertical):
 * os filtros e a luz continuam trabalhando em pixels do jogo. Ela substitui a
 * outra na tela; o brilho e as contas em pixels continuam com a outra. layers e
 * colors (opcionais): os mapas de video_upload_light e de VideoReveal no mesmo
 * tamanho. Sem o mapa que a luz da imagem pede, fica a outra. */
void video_upload_detail(const uint32_t *rgba, const uint8_t *layers, const uint8_t *colors);
/* Largura do pixel do jogo em relação à altura, com VIDEO_ASPECT_SQUARE e com
 * VIDEO_ASPECT_TV. Padrão: 1 e 8/7, os do SNES. */
void video_set_pixel_aspect(float square, float tv);

/* Brilho (aprimoramentos visuais). Chame depois de video_upload_game, que
 * apaga o brilho da imagem anterior. mask: um byte por pixel da imagem do
 * jogo (0 a 255: quanto o pixel brilha com a própria cor), do mesmo tamanho
 * dela, pitch em bytes. Os pixels marcados ganham um halo em duas escalas,
 * somado à imagem com mistura "tela" (não estoura para o branco chapado). */
void video_upload_glow(const uint8_t *mask, int w, int h, int pitch);
/* Opcional, depois de video_upload_glow: cores (bytes R,G,B,A, pitch em
 * pixels) que valem no lugar das do jogo onde A = 255, para brilhar onde o
 * jogo não desenhou o sprite neste quadro. Vale até o próximo
 * video_upload_glow. */
void video_upload_glow_color(const uint32_t *rgba, int w, int h, int pitch);
/* Mancha de luz por cima do jogo (rastros), em pixels da imagem do jogo:
 * centro, raio (a mancha é exp(-(d / raio)^2)) e cor 0xRRGGBBAA, com A =
 * força. Vale até o próximo video_upload_game. */
void video_glow_spot(float x, float y, float radius, uint32_t rgba);
/* Força do brilho e das manchas: 0 desliga (padrão), 1 normal. */
void video_set_glow_strength(float strength);

/* Luz no cenário (aprimoramentos visuais). Chame depois de video_upload_game,
 * que apaga a luz da imagem anterior. layers: um byte por pixel da imagem do
 * jogo (pitch em bytes) com um código de 0 a 255 (de onde veio o pixel);
 * weight[código] (0 a 1) diz quanto o pixel recebe de luz. Cada luz soma, em
 * volta do centro (pixels da imagem do jogo), cor * força * (1 - d²/raio²)²;
 * o pixel ganha a luz proporcional à própria cor, mais um pouco da cor da luz
 * (cenário escuro também acende). strength: 0 desliga, 1 normal. A imagem
 * iluminada substitui a do jogo para os filtros; o brilho continua lendo a
 * original. emit (opcional, mesmo formato de layers): quanto cada pixel
 * ilumina em volta (luz de área do cenário que brilha: a cor do pixel,
 * desfocada, somada às luzes). */
#define VIDEO_MAX_LIGHTS 16
typedef struct VideoLight {
  float x, y, radius;
  float r, g, b; /* 0 a 1 */
  float power;   /* 0 a 1 */
  int shadow;    /* 0: passa por tudo; 1 a VIDEO_MAX_SHADOWS: a fonte de sombra (VideoShadow) que a bloqueia */
} VideoLight;
/* Profundidade (opcional): os pixels com weight[código] > 0 são do fundo
 * distante. Cada um é desfocado só com os vizinhos que também são do fundo
 * (a borda com o que está na frente fica nítida), perde parte da saturação e
 * vai para perto da cor haze (a névoa: por exemplo, a média do fundo), na
 * proporção do peso. Roda antes da luz. */
typedef struct VideoDepth {
  float weight[256];
  float haze[3]; /* 0 a 1 */
} VideoDepth;
/* Sombra (opcional): luz bloqueada. Cada fonte de sombra é uma luz de área
 * (x, y, raio size) no plano dos personagens, um pouco à frente; o cenário que
 * recebe (receiver[código] > 0) fica atrás. Um pixel p do cenário vê a fonte
 * L pelo ponto q = p + (L - p) x depth do plano dos personagens: se q cai num
 * pixel que projeta, a luz não chega. Cinco amostras pelo disco da fonte dão
 * a penumbra; a sombra cresce e se espalha com a luz perto. As luzes com
 * shadow = s + 1 são multiplicadas pela visibilidade da fonte s, e o pixel
 * escurece na proporção da luz bloqueada que chegaria a ele (x dark, até
 * 70%): a sombra só existe onde a luz chegaria e some com ela.
 * caster[código]: bits VIDEO_CAST_*; o principal não projeta abaixo de
 * floor_y (os pés: o chão em que ele pisa). Pixels que projetam a menos de
 * size da fonte também não contam. */
#define VIDEO_MAX_SHADOWS 4
#define VIDEO_CAST_OTHER 1u                     /* projeta */
#define VIDEO_CAST_MAIN 2u                      /* projeta, é o personagem principal */
#define VIDEO_CAST_SKIP(s) (4u << (s))          /* não bloqueia a fonte s (a luz está nele) */
typedef struct VideoShadow {
  uint8_t caster[256];
  float receiver[256];
  int n;
  float x[VIDEO_MAX_SHADOWS], y[VIDEO_MAX_SHADOWS], size[VIDEO_MAX_SHADOWS];
  float depth;   /* D / (D + h): 0 sem sombra, perto de 1 sombra enorme */
  float floor_y; /* pés do personagem principal, em pixels da imagem */
  float dark;    /* quanto a luz bloqueada escurece o pixel */
} VideoShadow;
/* Escuro revelado pela luz (opcional; chamar antes de video_upload_light,
 * vale para a imagem enviada a seguir): o jogo escureceu o cenário
 * subtraindo uma cor fixa (sub) das camadas marcadas em layer (fundo e BG1 a
 * BG4, pelos códigos do mapa das camadas). Onde chega luz, a subtração é
 * desfeita na proporção dela (luz x gain, até 1): a cor original do pixel
 * (palette[colors[p]], RGBA já com o brilho da tela) aparece sob a luz. colors:
 * índice da CGRAM de cada pixel, do mesmo tamanho do mapa das camadas. NULL
 * desliga. */
typedef struct VideoReveal {
  const uint8_t *colors;
  int pitch;
  uint8_t palette[256 * 4];
  float sub[3]; /* 0 a 1 */
  bool layer[5];
  float gain;
} VideoReveal;
void video_upload_reveal(const VideoReveal *reveal);
void video_upload_light(const uint8_t *layers, int w, int h, int pitch, const float weight[256],
                        const VideoLight *lights, int n, const uint8_t *emit, float strength,
                        const VideoDepth *depth, const VideoShadow *shadow);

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
/* Troca o conteúdo de uma imagem criada (o tamanho pode mudar). */
void video_image_update(int image, const uint32_t *rgba, int w, int h);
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

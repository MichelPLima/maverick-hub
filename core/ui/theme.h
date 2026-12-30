/*
 * Identidade visual do Maverick Hub: peças de desenho comuns à tela inicial e
 * ao menu. Inspirada nas telas de 16 bits da série X (azul profundo, metal
 * com rebites, letras cromadas, visor verde, cantos piscando), toda desenhada
 * aqui com retângulos e a fonte do core; nenhuma arte do jogo.
 *
 * Medidas em "unidades": a tela é pensada em 480 x 270 unidades e theme_unit
 * diz quantos pixels vale uma. O texto usa escalas inteiras (theme_text_scale)
 * para os pixels da fonte ficarem iguais.
 */
#ifndef MMX_CORE_THEME_H
#define MMX_CORE_THEME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "video/video.h"

#ifdef __cplusplus
extern "C" {
#endif

#define THEME_W 480.0f
#define THEME_H 270.0f

/* Pixels por unidade e o canto da área de 480 x 270 centrada na tela. */
float theme_unit(int fb_w, int fb_h, float *ox, float *oy);
/* Escala inteira de texto para k unidades por pixel da fonte (mínimo 1). */
float theme_text_scale(float u, float k);
/* Milissegundos desde o início, para as animações. */
uint32_t theme_ticks(void);

/* Fundo da tela toda: degradê, faixas diagonais e linhas de varredura. */
void theme_background(float fw, float fh, float u);
/* Escurece o que está atrás (o jogo, sob o menu). */
void theme_shade(float fw, float fh);
/* Barra de metal horizontal (cabeçalho e rodapé). */
void theme_bar(float x, float y, float w, float h, float u);
/* Painel de metal com moldura chanfrada e rebites. lit: moldura acesa (item
 * escolhido); dim: apagado (indisponível). */
void theme_panel(float x, float y, float w, float h, float u, bool lit, bool dim);
/* Visor verde de cristal líquido, com moldura de metal. */
void theme_lcd(float x, float y, float w, float h, float u);
/* Cantos em L piscando em volta do retângulo escolhido. */
void theme_brackets(float x, float y, float w, float h, float u);
/* Seta cheia (triângulo em degraus), apontando para cima (dir < 0) ou para
 * baixo (dir > 0), com a ponta em (cx, tip_y). */
void theme_arrow_v(float cx, float tip_y, float size, int dir, uint32_t rgba);

/* Estilos de texto. */
extern const TextStyle theme_chrome;   /* azul cromado, contorno escuro */
extern const TextStyle theme_chrome_off; /* cinza, para o indisponível */
extern const TextStyle theme_red;      /* vermelho cromado */
extern const TextStyle theme_gold;     /* dourado */
extern const TextStyle theme_white;    /* branco com sombra */
extern const TextStyle theme_dim;      /* azul acinzentado */
extern const TextStyle theme_lcd_text; /* verde do visor */
extern const TextStyle theme_lcd_dim;  /* verde apagado do visor */
extern const TextStyle theme_ok;       /* verde vivo */
extern const TextStyle theme_warn;     /* laranja */
extern const TextStyle theme_error;    /* vermelho */

/* Texto com quebra de linha por palavra em max_w pixels. Devolve a altura
 * usada. Linhas além de max_lines (0 = sem limite) são cortadas. */
float theme_text_wrap(float x, float y, float scale, const TextStyle *st, const char *text, float max_w,
                      int max_lines);
/* A primeira linha desse texto, em line. Devolve o resto dele ("": acabou). */
const char *theme_wrap_next(float scale, const TextStyle *st, const char *text, float max_w, char *line, size_t size);

/* Dica de rodapé: partes "TECLA: ação" separadas por três espaços, a tecla
 * em dourado e a ação em branco. */
void theme_hint(float x, float y, float ts, const char *hint);
float theme_hint_width(float ts, const char *hint);

#ifdef __cplusplus
}
#endif

#endif

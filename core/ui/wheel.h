/*
 * Roda de armas: a parte que não depende do jogo. O analógico abre a roda e
 * aponta uma vaga; soltar escolhe. O desenho fica em volta do personagem, com
 * o ícone, a energia e o nome de cada vaga. O jogo preenche as vagas a cada
 * quadro e faz a troca (docs/context/roda-de-armas.md).
 */
#ifndef MMX_CORE_WHEEL_H
#define MMX_CORE_WHEEL_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WHEEL_MAX_SLOTS 12
#define WHEEL_ICON 16 /* lado da vaga, em pixels do jogo */

typedef struct WheelSlot {
  bool used;    /* existe este lugar na roda; a vaga 0 fica no alto, no sentido do relógio */
  bool owned;   /* dá para escolher */
  bool current; /* já está na mão */
  bool dim;     /* não adianta escolher agora (sem energia, vida cheia) */
  int image;    /* video_image_create; -1: nenhuma */
  float energy; /* 0 a 1; negativo: sem barra */
  const char *name;
} WheelSlot;

typedef struct Wheel {
  bool open;
  int aim;    /* vaga apontada, -1: nenhuma */
  float show; /* 0 a 1: aparece e some aos poucos */
} Wheel;

void wheel_reset(Wheel *w);
/* O analógico deste quadro (-1 a 1, y para baixo). can: a roda pode abrir.
 * Devolve a vaga escolhida ao soltar, ou -1. */
int wheel_update(Wheel *w, const WheelSlot *slots, int n, bool can, float x, float y);
/* Por cima do jogo; (px, py): o personagem, em pixels da imagem do jogo. */
void wheel_draw(const Wheel *w, const WheelSlot *slots, int n, float px, float py);

/* A vaga vazia: moldura de metal arredondada, com o fundo escuro. */
void wheel_frame(uint32_t out[WHEEL_ICON * WHEEL_ICON]);
/* A mesma com um tanque dentro. */
void wheel_tank_icon(uint32_t out[WHEEL_ICON * WHEEL_ICON], const uint32_t *glyph, int gw, int gh);

/* Testes: MMX_WHEEL_STICK="quadro-quadro:x:y,..." empurra o analógico direito;
 * MMX_WHEEL_AT="quadro:vaga,..." usa o atalho das teclas (100 = sub-tanque).
 * Devolve a vaga do atalho neste quadro, ou -1. */
int wheel_test(long frame, float *x, float *y);

#ifdef __cplusplus
}
#endif

#endif

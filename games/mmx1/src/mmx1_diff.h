/*
 * Níveis de dificuldade do X1: multiplicam o dano que o X toma e o que os
 * inimigos tomam. Detalhes da ROM em docs/context/mmx1-dificuldade.md.
 *
 * Opção mmx1.difficulty:
 *   very_easy  Muito fácil: o X toma 1/3 do dano, os inimigos 3x
 *   easy       Fácil: o X toma 1/2, os inimigos 2x
 *   normal     o original (padrão)
 *   hard       Difícil: o X toma 2x, os inimigos 1/2
 *   nightmare  Pesadelo Maverick: o X morre no primeiro dano, os inimigos 1/2
 */
#ifndef MMX1_DIFF_H
#define MMX1_DIFF_H

/* Registra os ganchos (antes de snes_hooks_install). */
void mmx1_diff_init(void);
/* Nome da opção ("normal", "hard"...); desconhecido vale normal. */
void mmx1_diff_set(const char *name);

extern const char *const mmx1_diff_values[];
extern const char *const mmx1_diff_labels[];
#define MMX1_DIFF_DEFAULT 2

#endif

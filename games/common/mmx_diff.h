/*
 * Níveis de dificuldade do X1, do X2 e do X3: multiplicam o dano que o X toma e o
 * que os inimigos tomam. Detalhes da ROM em docs/context/mmx1-dificuldade.md.
 *
 * Opção <id>.difficulty:
 *   very_easy  Muito fácil: o X toma 1/3 do dano, os inimigos 3x
 *   easy       Fácil: o X toma 1/2, os inimigos 2x
 *   normal     o original (padrão)
 *   hard       Difícil: o X toma 2x, os inimigos 1/2
 *   nightmare  Pesadelo Maverick: o X morre no primeiro dano, os inimigos 1/2
 */
#ifndef MMX_DIFF_H
#define MMX_DIFF_H

#include <stdbool.h>
#include <stdint.h>

/* Onde cada jogo faz as contas de dano. */
typedef struct MmxDiffGame {
  /* Dano no X: as rotinas põem o dano em $0000 (já cortado pela armadura) e
   * fazem vida - $0000; zero ou menos mata. O gancho fica no LDA da vida. */
  uint32_t hook_x_damage[2];
  /* Dano nos inimigos: vida (+$27 do objeto, & $7F) - tabela,y (dano da arma
   * contra o inimigo); zero ou menos mata. O gancho fica no SBC, com A =
   * vida e X = objeto. */
  uint32_t hook_enemy_damage;
  uint16_t damage_table;
  /* Fila dos inimigos: $40 bytes cada. */
  uint16_t enemies;
  int enemy_count;
  /* Luta que o roteiro decide: o dano fica o original. Pode ser NULL. */
  bool (*scripted_fight)(const uint8_t *ram);
} MmxDiffGame;

/* Registra os ganchos (antes de snes_hooks_install). game precisa continuar
 * válido. */
void mmx_diff_init(const MmxDiffGame *game);
/* Nome da opção ("normal", "hard"...); desconhecido vale normal. */
void mmx_diff_set(const char *name);

extern const char *const mmx_diff_values[];
extern const char *const mmx_diff_labels[];
#define MMX_DIFF_DEFAULT 2

#endif

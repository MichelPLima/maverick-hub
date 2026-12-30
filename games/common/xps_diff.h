/*
 * Níveis de dificuldade do X4 e do X5: multiplicam o dano que o jogador toma e
 * o que os inimigos tomam, com os mesmos valores dos jogos do SNES
 * (games/common/mmx_diff.h). Cada jogo põe os ganchos no dano do jogador; o dos
 * inimigos é igual nos dois e fica aqui.
 */
#ifndef XPS_DIFF_H
#define XPS_DIFF_H

#include "xps.h"

/* Valor da opção <id>.difficulty; desconhecido vale "normal", o original. */
void xps_diff_set(const char *name);
/* O nível é o do jogo: os ganchos só passam para a rotina original. */
bool xps_diff_original(void);
/* O nível mata no primeiro dano. */
bool xps_diff_kills(void);

/* Dano no jogador, de 0 a 0x7F, já com o nível. O resto da fração fica para o
 * próximo, para o dano fraco não sumir nem ficar inteiro. */
int xps_diff_player(int dmg);
/* Desfaz a última conta de xps_diff_player: o golpe não valeu. */
void xps_diff_player_undo(void);

typedef struct XpsDiffEnemies {
  uint32_t objects, count, size; /* fila dos inimigos e chefes, no máximo XPS_DIFF_ENEMIES */
  uint32_t hit;                  /* rotina "um tiro (a1) acertou um objeto (a0)" */
  /* Dano que a rotina vai tirar com esse tiro; table: a tabela do objeto, 2
   * bytes por tipo de tiro (a reação e o dano). NULL: o da linha do tiro. */
  int (*damage)(const Psx *p, uint32_t table, uint32_t shot);
} XpsDiffEnemies;
#define XPS_DIFF_ENEMIES 64

/* O dano da linha do tiro. */
int xps_diff_table(const Psx *p, uint32_t table, uint32_t shot);

/* e precisa continuar válido. */
void xps_diff_install(PsxBlockFn *table, const XpsDiffEnemies *e);

#endif

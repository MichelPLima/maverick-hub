/*
 * MSU-1 dos jogos da série X no SNES: troca as músicas do SPC por faixas PCM
 * do usuário, mantendo os efeitos sonoros do jogo. O driver de som e a fila
 * de comandos são os mesmos nos jogos, em endereços diferentes. Detalhes em
 * docs/context/mmx1-som.md, mmx2-motor.md e mmx3-motor.md.
 *
 * Opções (<id> é mmx1, mmx2 ou mmx3):
 *   <id>.msu1 = on|off           (padrão off)
 *   <id>.msu1.dir = pasta        (padrão <dados do usuário>/msu1/<id>)
 *   <id>.msu1.prefix = nome      (padrão <id>: arquivos <id>-<n>.pcm)
 *   <id>.msu1.volume = 0..100    (padrão 80)
 *   <id>.msu1.track.<XX> = n     (música $XX do jogo -> faixa n; 0 deixa
 *                                 no SPC; padrão: a numeração dos pacotes
 *                                 MSU-1, $XX - $10 no X1, - $11 no X2 e no X3)
 */
#ifndef MMX_GAMES_COMMON_MSU_H
#define MMX_GAMES_COMMON_MSU_H

#include <stdbool.h>
#include <stdint.h>

#include "options/options.h"

typedef struct MmxMsuGame {
  const char *id;
  uint32_t play_scene;    /* entrada da rotina que toca a música da cena A */
  uint32_t hook_new_song; /* LDY #$FA, com a música nova em A e em $7EFFFD */
  uint32_t hook_restart;  /* LDA #$FB: a mesma música recomeça */
  uint32_t upload_song;   /* STA $7EFFFD; LDY #$FA; envia o bloco da música A */
  uint32_t enqueue_stop;  /* SEP #$30; LDA #$F0; põe (A, Y) na fila */
  uint16_t ram_queue;     /* comando, parâmetro (16 entradas) */
  uint16_t ram_queue_wr;  /* índice de escrita */
  int first_song, last_song, track_base; /* faixa = música - track_base */
} MmxMsuGame;

/* game precisa continuar válido. */
void mmx_msu_init(const MmxMsuGame *game, const Options *o, const char *default_dir);
/* Liga ou desliga. Vale a partir da próxima música do jogo. */
void mmx_msu_set_enabled(bool on);
/* Depois de cada quadro: segue os fades e paradas que o jogo pediu. */
void mmx_msu_after_frame(void);
/* Save state: o SPC está calado porque a música vai pelo MSU-1? Gravado
 * junto com o estado e devolvido a mmx_msu_after_load depois de carregar
 * (a posição na faixa não volta: ela recomeça). Depois de reiniciar o
 * console, mmx_msu_after_load(false). */
bool mmx_msu_spc_stale(void);
void mmx_msu_after_load(bool spc_stale);
/* Rebobinar: a cada estado que volta, a faixa fica parada onde está; no fim,
 * segue dali se ainda é a música da cena, ou troca. */
void mmx_msu_rewind(bool spc_stale);
void mmx_msu_rewind_end(void);

#endif

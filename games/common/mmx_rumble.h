/*
 * Vibração do controle nos três jogos: dano no X, tiro carregado e explosões.
 *
 * Só lê a RAM depois de cada quadro e chama hub_input_rumble:
 *   dano       a vida caiu desde o quadro anterior (morte: mais forte);
 *   tiro       as faíscas da carga sumiram e nasceu um tiro na fila do X;
 *              mais tempo de carga, mais força;
 *   explosão   nasceu um objeto de explosão na fila dos efeitos (inimigo ou
 *              chefe destruído).
 *
 * Opção input.rumble (padrão off), comum aos jogos. MMX_RUMBLE_TRACE=1 mostra
 * cada pulso no log (testes).
 */
#ifndef MMX_RUMBLE_H
#define MMX_RUMBLE_H

#include <stdbool.h>

#include "mmx_glow.h"

typedef struct MmxRumbleGame {
  bool (*playing)(const uint8_t *ram); /* numa fase, com a pessoa jogando */
  const MmxGlowGame *objects;  /* carga e fila dos tiros */
  uint16_t hp;                 /* vida, bits 0-6 */
  uint16_t fx_first, fx_end;   /* efeitos, $20 cada */
  uint8_t explosion;           /* tipo (+$0A) da explosão */
} MmxRumbleGame;

/* game precisa continuar válido. */
void mmx_rumble_init(const MmxRumbleGame *game);
void mmx_rumble_set_enabled(bool on);
/* Esquece o quadro anterior (save state, jogo recomeçado). */
void mmx_rumble_reset(void);
void mmx_rumble_after_frame(void);

#endif

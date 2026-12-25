/*
 * Rebobinar: guarda o estado do console a cada dois quadros e volta por ele.
 *
 * Só o estado mais novo fica inteiro; os outros viram a diferença para o
 * seguinte (XOR, com os trechos iguais pulados), numa área fixa de memória. Ao
 * encher, os mais velhos saem. Com 32 MiB cabem uns dois minutos.
 *
 * Só com o jogo interpretado (como os save states): o código recompilado em
 * fibers tem estado fora da máquina.
 */
#ifndef MMX_BACKENDS_SNES_REWIND_H
#define MMX_BACKENDS_SNES_REWIND_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Quadros entre dois estados. */
#define SNES_REWIND_STEP 2

/* Reserva ou solta a memória. Desligar esquece tudo. */
void snes_rewind_set_enabled(bool on);
bool snes_rewind_enabled(void);
/* Esquece tudo (outro jogo, outra partida). */
void snes_rewind_clear(void);

/* Depois de cada quadro jogado: guarda o estado, de dois em dois quadros. tag
 * volta com ele (o que o jogo precisa lembrar fora da máquina). */
void snes_rewind_push(uint8_t tag);
/* Volta ao estado anterior; no mais velho, fica nele. false se não há nenhum.
 * O quadro seguinte desenha a imagem dele. */
bool snes_rewind_pop(uint8_t *tag);
/* Quanto dá para voltar, em segundos de jogo. */
float snes_rewind_seconds(void);

/* Estado avulso em memória (treino). size recebe o tamanho; liberar com free. */
uint8_t *snes_memstate_save(int *size);
bool snes_memstate_load(const uint8_t *state, int size);

/* Para os testes: estados guardados e bytes usados. */
int snes_rewind_count(void);
int snes_rewind_bytes(void);

#ifdef __cplusplus
}
#endif

#endif

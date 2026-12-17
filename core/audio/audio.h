/*
 * Áudio do hub: um dispositivo SDL estéreo de 16 bits (48 kHz por padrão),
 * alimentado por um anel que o laço principal enche uma vez por quadro.
 *
 * A fonte principal é o console (no SNES, 32.040 Hz), reamostrada aqui com
 * interpolação cúbica. Fontes extras (MSU-1) são somadas por um callback na
 * taxa de saída. Um controle dinâmico de taxa (até ±0,5%) mantém o anel perto
 * do alvo, para que a diferença entre o relógio do jogo e o da placa de som
 * não acumule atraso nem cause estalos.
 */
#ifndef MMX_CORE_AUDIO_H
#define MMX_CORE_AUDIO_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Soma frames amostras estéreo (L,R intercalados, na escala de 16 bits, em
 * int32 para não saturar antes da hora) em out, que já tem a fonte principal.
 * rate é a taxa de saída. */
typedef void (*AudioMixFn)(int32_t *out, int frames, int rate, void *user);

/* O SDL já precisa ter SDL_INIT_AUDIO. Sem dispositivo, as funções não fazem
 * nada (modo headless). */
bool audio_init(int rate, int latency_ms);
void audio_shutdown(void);

/* Testes sem dispositivo: em vez de tocar, grava a saída (já mixada) num WAV.
 * Use no lugar de audio_init. */
bool audio_init_capture(const char *wav_path, int rate);
int audio_rate(void);

/* Fonte extra (uma só por enquanto; NULL desliga). */
void audio_set_mixer(AudioMixFn fn, void *user);

/* Amostras do console de um quadro: frames pares L,R a in_rate Hz. */
void audio_push(const int16_t *samples, int frames, double in_rate);

/* Volume geral, 0 a 100. */
void audio_set_volume(int percent);

/* Silencia sem perder a posição (menu aberto). */
void audio_set_paused(bool paused);

/* Depois de uma pausa sem amostras (menu aberto), completa o anel com
 * silêncio até o alvo. Sem isso o anel volta vazio e o controle de taxa
 * passa segundos tocando até 2% mais devagar (som arrastado) até enchê-lo. */
void audio_resync(void);

#ifdef __cplusplus
}
#endif

#endif

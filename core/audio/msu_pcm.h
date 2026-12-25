/*
 * Faixas de áudio no formato PCM do MSU-1: "MSU1", ponto de loop (uint32, em
 * amostras estéreo), depois PCM de 16 bits estéreo little-endian a 44.100 Hz.
 *
 * O tocador lê o arquivo aos poucos no laço principal (via o mixer do
 * core/audio), repete a partir do ponto de loop, faz fade e reamostra para a
 * taxa de saída. As faixas são do usuário: o projeto não traz nenhuma.
 */
#ifndef MMX_CORE_MSU_PCM_H
#define MMX_CORE_MSU_PCM_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Pasta e prefixo das faixas: <dir>/<prefix>-<n>.pcm. */
void msu_pcm_set_location(const char *dir, const char *prefix);
bool msu_pcm_track_exists(int track);

/* Começa a faixa do início (com repetição). false se o arquivo não existe
 * ou não é PCM do MSU-1. */
bool msu_pcm_play(int track);
void msu_pcm_stop(void);
/* Leva o volume a zero em frames_60hz quadros e para. */
void msu_pcm_fade_out(int frames_60hz);
bool msu_pcm_fading(void);
/* Para no lugar, em silêncio, sem perder a posição. */
void msu_pcm_set_paused(bool paused);
bool msu_pcm_playing(void);
int msu_pcm_current(void);

/* Volume da faixa, 0 a 100. */
void msu_pcm_set_volume(int percent);

/* Mixer para audio_set_mixer (soma a faixa no buffer). */
void msu_pcm_mix(int32_t *out, int frames, int rate, void *user);

#ifdef __cplusplus
}
#endif

#endif

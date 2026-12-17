/* Áudio do hub: ver audio.h. */
#include "audio.h"

#include <SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RING_FRAMES 16384 /* potência de 2 */
#define MAX_OUT 4096

static struct {
  SDL_AudioDeviceID dev;
  int rate;
  int target; /* frames no anel que queremos manter */
  int16_t ring[RING_FRAMES * 2];
  volatile uint32_t rd, wr; /* em frames; rd só pelo callback, wr só pelo laço */
  double pos;               /* posição fracionária na fonte */
  float hist[4][2];         /* últimas 4 amostras da fonte, para a cúbica */
  AudioMixFn mix;
  void *mix_user;
  int volume;
  bool paused;
  int32_t acc[MAX_OUT * 2];
  FILE *capture;
  uint32_t captured; /* frames gravados */
} A;

static void put32(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)v;
  p[1] = (uint8_t)(v >> 8);
  p[2] = (uint8_t)(v >> 16);
  p[3] = (uint8_t)(v >> 24);
}

static void write_wav_header(void) {
  uint8_t h[44];
  memcpy(h, "RIFF", 4);
  put32(h + 4, 36 + A.captured * 4);
  memcpy(h + 8, "WAVEfmt ", 8);
  put32(h + 16, 16);
  h[20] = 1; h[21] = 0; h[22] = 2; h[23] = 0; /* PCM, estéreo */
  put32(h + 24, (uint32_t)A.rate);
  put32(h + 28, (uint32_t)A.rate * 4);
  h[32] = 4; h[33] = 0; h[34] = 16; h[35] = 0;
  memcpy(h + 36, "data", 4);
  put32(h + 40, A.captured * 4);
  fseek(A.capture, 0, SEEK_SET);
  fwrite(h, 1, sizeof(h), A.capture);
  fseek(A.capture, 0, SEEK_END);
}

bool audio_init_capture(const char *wav_path, int rate) {
  memset(&A, 0, sizeof(A));
  A.volume = 100;
  A.rate = rate;
  A.target = rate / 10;
  A.capture = fopen(wav_path, "wb");
  if (!A.capture) return false;
  write_wav_header();
  return true;
}

static void SDLCALL callback(void *user, Uint8 *stream, int len) {
  (void)user;
  int16_t *out = (int16_t *)stream;
  int frames = len / 4;
  uint32_t rd = A.rd, wr = A.wr;
  int avail = (int)(wr - rd);
  int n = avail < frames ? avail : frames;
  for (int i = 0; i < n; i++) {
    uint32_t k = (rd + (uint32_t)i) & (RING_FRAMES - 1);
    out[i * 2] = A.ring[k * 2];
    out[i * 2 + 1] = A.ring[k * 2 + 1];
  }
  /* Falta de amostras: repete a última, com queda, em vez de cortar seco. */
  int16_t l = n ? out[(n - 1) * 2] : 0, r = n ? out[(n - 1) * 2 + 1] : 0;
  for (int i = n; i < frames; i++) {
    l = (int16_t)(l * 15 / 16);
    r = (int16_t)(r * 15 / 16);
    out[i * 2] = l;
    out[i * 2 + 1] = r;
  }
  A.rd = rd + (uint32_t)n;
}

bool audio_init(int rate, int latency_ms) {
  memset(&A, 0, sizeof(A));
  A.volume = 100;
  if (!SDL_WasInit(SDL_INIT_AUDIO)) return false;
  SDL_AudioSpec want, have;
  SDL_zero(want);
  want.freq = rate;
  want.format = AUDIO_S16SYS;
  want.channels = 2;
  want.samples = 512;
  want.callback = callback;
  A.dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
  if (!A.dev) {
    SDL_Log("audio: sem dispositivo (%s)", SDL_GetError());
    return false;
  }
  A.rate = have.freq;
  A.target = A.rate * latency_ms / 1000;
  if (A.target < have.samples * 2) A.target = have.samples * 2;
  SDL_PauseAudioDevice(A.dev, 0);
  return true;
}

void audio_shutdown(void) {
  if (A.dev) SDL_CloseAudioDevice(A.dev);
  A.dev = 0;
  if (A.capture) {
    write_wav_header();
    fclose(A.capture);
    A.capture = NULL;
  }
}

int audio_rate(void) { return A.rate ? A.rate : 48000; }

void audio_set_mixer(AudioMixFn fn, void *user) {
  if (A.dev) SDL_LockAudioDevice(A.dev);
  A.mix = fn;
  A.mix_user = user;
  if (A.dev) SDL_UnlockAudioDevice(A.dev);
}

void audio_set_volume(int percent) { A.volume = percent < 0 ? 0 : percent > 100 ? 100 : percent; }

void audio_set_paused(bool paused) { A.paused = paused; }

void audio_resync(void) {
  if (!A.dev) return;
  SDL_LockAudioDevice(A.dev);
  uint32_t fill = A.wr - A.rd;
  if (fill < (uint32_t)A.target) {
    for (uint32_t i = fill; i < (uint32_t)A.target; i++) {
      uint32_t k = (A.rd + i) & (RING_FRAMES - 1);
      A.ring[k * 2] = A.ring[k * 2 + 1] = 0;
    }
    A.wr = A.rd + (uint32_t)A.target;
  }
  SDL_UnlockAudioDevice(A.dev);
}

/* Hermite cúbica entre h1 e h2. */
static float cubic(float h0, float h1, float h2, float h3, float t) {
  float c0 = h1, c1 = 0.5f * (h2 - h0), c2 = h0 - 2.5f * h1 + 2.0f * h2 - 0.5f * h3,
        c3 = 0.5f * (h3 - h0) + 1.5f * (h1 - h2);
  return ((c3 * t + c2) * t + c1) * t + c0;
}

void audio_push(const int16_t *samples, int frames, double in_rate) {
  if ((!A.dev && !A.capture) || frames <= 0) return;
  uint32_t fill = A.capture ? (uint32_t)A.target : A.wr - A.rd;
  /* Controle de taxa: anel acima do alvo, produz um pouco menos. Até 2%: numa
   * tela de 120 Hz que entrega 118,6 trocas por segundo, o jogo roda 1,3% mais
   * devagar e o som acompanha (o tom cai na mesma proporção). */
  double err = ((double)fill - (double)A.target) / (double)A.target;
  if (err > 1) err = 1;
  if (err < -1) err = -1;
  double step = in_rate / (double)A.rate * (1.0 + 0.02 * err);

  int n = 0;
  for (int i = 0; i < frames; i++) {
    for (int k = 0; k < 3; k++) {
      A.hist[k][0] = A.hist[k + 1][0];
      A.hist[k][1] = A.hist[k + 1][1];
    }
    A.hist[3][0] = samples[i * 2];
    A.hist[3][1] = samples[i * 2 + 1];
    /* Gera as saídas entre hist[1] e hist[2]. */
    while (A.pos < 1.0 && n < MAX_OUT) {
      float t = (float)A.pos;
      A.acc[n * 2] = (int32_t)cubic(A.hist[0][0], A.hist[1][0], A.hist[2][0], A.hist[3][0], t);
      A.acc[n * 2 + 1] = (int32_t)cubic(A.hist[0][1], A.hist[1][1], A.hist[2][1], A.hist[3][1], t);
      n++;
      A.pos += step;
    }
    A.pos -= 1.0;
  }
  if (A.mix) A.mix(A.acc, n, A.rate, A.mix_user);

  if (A.capture) {
    int16_t out[MAX_OUT * 2];
    for (int i = 0; i < n * 2; i++) {
      int32_t v = A.acc[i] * A.volume / 100;
      out[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
    }
    fwrite(out, 4, (size_t)n, A.capture);
    A.captured += (uint32_t)n;
    return;
  }

  /* Anel cheio demais (o laço correu na frente): descarta o excesso. */
  fill = A.wr - A.rd;
  if (fill + (uint32_t)n > RING_FRAMES - 1) return;
  int vol = A.paused ? 0 : A.volume;
  for (int i = 0; i < n; i++) {
    uint32_t k = (A.wr + (uint32_t)i) & (RING_FRAMES - 1);
    for (int c = 0; c < 2; c++) {
      int32_t v = A.acc[i * 2 + c] * vol / 100;
      A.ring[k * 2 + c] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
    }
  }
  SDL_LockAudioDevice(A.dev);
  A.wr += (uint32_t)n;
  SDL_UnlockAudioDevice(A.dev);
}

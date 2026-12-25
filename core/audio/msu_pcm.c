/* Faixas PCM do MSU-1: ver msu_pcm.h. */
#include "msu_pcm.h"

#include "util/fs.h"

#include <stdio.h>
#include <string.h>

#define PCM_RATE 44100.0
#define HEADER 8
#define CHUNK 4096 /* amostras estéreo lidas por vez */

static struct {
  char dir[1024];
  char prefix[64];
  FILE *f;
  int track;
  uint32_t loop;   /* em amostras */
  uint32_t length; /* em amostras */
  uint32_t pos;    /* próxima amostra a ler do arquivo */
  int16_t buf[CHUNK * 2];
  int buf_n, buf_i;
  double frac;
  int16_t prev[2], cur[2]; /* duas amostras para a interpolação linear */
  float gain;              /* fade: 1 -> 0 */
  float fade_step;
  bool paused; /* rebobinando */
  int volume;
} M = {.volume = 100, .track = -1};

void msu_pcm_set_location(const char *dir, const char *prefix) {
  snprintf(M.dir, sizeof(M.dir), "%s", dir ? dir : "");
  snprintf(M.prefix, sizeof(M.prefix), "%s", prefix ? prefix : "");
}

static void track_path(int track, char *out, size_t n) {
  size_t len = strlen(M.dir);
  const char *sep = len && M.dir[len - 1] != '/' && M.dir[len - 1] != '\\' ? "/" : "";
  snprintf(out, n, "%s%s%s-%d.pcm", M.dir, sep, M.prefix, track);
}

bool msu_pcm_track_exists(int track) {
  if (!M.dir[0]) return false;
  char path[1200];
  track_path(track, path, sizeof(path));
  FILE *f = fs_fopen(path, "rb");
  if (!f) return false;
  char magic[4];
  bool ok = fread(magic, 1, 4, f) == 4 && memcmp(magic, "MSU1", 4) == 0;
  fclose(f);
  return ok;
}

void msu_pcm_stop(void) {
  if (M.f) fclose(M.f);
  M.f = NULL;
  M.track = -1;
}

bool msu_pcm_play(int track) {
  msu_pcm_stop();
  char path[1200];
  track_path(track, path, sizeof(path));
  FILE *f = fs_fopen(path, "rb");
  if (!f) return false;
  uint8_t h[HEADER];
  if (fread(h, 1, HEADER, f) != HEADER || memcmp(h, "MSU1", 4) != 0) {
    fclose(f);
    fprintf(stderr, "msu1: %s não é PCM do MSU-1\n", path);
    return false;
  }
  fseek(f, 0, SEEK_END);
  long size = ftell(f);
  fseek(f, HEADER, SEEK_SET);
  M.f = f;
  M.track = track;
  M.loop = (uint32_t)h[4] | ((uint32_t)h[5] << 8) | ((uint32_t)h[6] << 16) | ((uint32_t)h[7] << 24);
  M.length = size > HEADER ? (uint32_t)((size - HEADER) / 4) : 0;
  if (M.loop >= M.length) M.loop = 0;
  M.pos = 0;
  M.buf_n = M.buf_i = 0;
  M.frac = 0;
  memset(M.prev, 0, sizeof(M.prev));
  memset(M.cur, 0, sizeof(M.cur));
  M.gain = 1.0f;
  M.fade_step = 0;
  fprintf(stderr, "msu1: tocando %s\n", path);
  return true;
}

void msu_pcm_fade_out(int frames_60hz) {
  if (!M.f) return;
  if (frames_60hz <= 0) {
    msu_pcm_stop();
    return;
  }
  M.fade_step = 1.0f / ((float)frames_60hz / 60.0f * 44100.0f);
}

bool msu_pcm_fading(void) { return M.f && M.fade_step > 0; }
void msu_pcm_set_paused(bool paused) { M.paused = paused; }
bool msu_pcm_playing(void) { return M.f != NULL; }
int msu_pcm_current(void) { return M.track; }
void msu_pcm_set_volume(int percent) { M.volume = percent < 0 ? 0 : percent > 100 ? 100 : percent; }

/* Próxima amostra do arquivo, com repetição. false no fim de uma faixa sem loop. */
static bool next_sample(int16_t out[2]) {
  if (M.buf_i >= M.buf_n) {
    if (M.pos >= M.length) {
      if (!M.length) return false;
      M.pos = M.loop;
      fseek(M.f, HEADER + (long)M.loop * 4, SEEK_SET);
    }
    uint32_t want = M.length - M.pos;
    if (want > CHUNK) want = CHUNK;
    size_t got = fread(M.buf, 4, want, M.f);
    if (!got) return false;
    M.buf_n = (int)got;
    M.buf_i = 0;
    M.pos += (uint32_t)got;
  }
  /* O PCM é little-endian; nos alvos do projeto (x64, arm64) também. */
  out[0] = M.buf[M.buf_i * 2];
  out[1] = M.buf[M.buf_i * 2 + 1];
  M.buf_i++;
  return true;
}

void msu_pcm_mix(int32_t *out, int frames, int rate, void *user) {
  (void)user;
  if (!M.f || M.paused) return;
  double step = PCM_RATE / (double)rate;
  float vol = (float)M.volume / 100.0f;
  for (int i = 0; i < frames; i++) {
    while (M.frac >= 1.0) {
      M.prev[0] = M.cur[0];
      M.prev[1] = M.cur[1];
      if (!next_sample(M.cur)) {
        msu_pcm_stop();
        return;
      }
      M.frac -= 1.0;
    }
    float t = (float)M.frac;
    float g = M.gain * vol;
    out[i * 2] += (int32_t)(((float)M.prev[0] + ((float)M.cur[0] - (float)M.prev[0]) * t) * g);
    out[i * 2 + 1] += (int32_t)(((float)M.prev[1] + ((float)M.cur[1] - (float)M.prev[1]) * t) * g);
    M.frac += step;
    if (M.fade_step > 0) {
      M.gain -= M.fade_step * (float)step;
      if (M.gain <= 0) {
        msu_pcm_stop();
        return;
      }
    }
  }
}

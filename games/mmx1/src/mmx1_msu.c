/*
 * MSU-1 do X1 (ver mmx1_msu.h e docs/context/mmx1-som.md).
 *
 * A rotina $8087B0 escolhe a música da cena. Em $8087C5 a música nova já está
 * em $7EFFFD e o código vai mandar o bloco dela ao SPC (LDY #$FA; JMP $86C6).
 * Em $8087D1 a música é a mesma que já está no SPC e o código manda o
 * comando $FB, que a recomeça. Com uma faixa PCM para a música, os dois
 * pontos desviam para $808879, que põe na fila o comando $F0 (para a música
 * do SPC; os efeitos continuam), e a faixa PCM toca no lugar. O parâmetro do
 * $F0 é $A5, para que a leitura da fila reconheça o comando como nosso.
 *
 * Quando a música não é enviada, o SPC fica com a anterior. Se depois a mesma
 * música for recomeçada sem faixa PCM (MSU-1 desligado no meio do caminho), o
 * gancho manda o bloco de novo em vez do $FB.
 */
#include "mmx1_msu.h"

#include <stdio.h>
#include <string.h>

#include "audio/msu_pcm.h"
#include "snes_frame.h"
#include "snes_hooks.h"

#define HOOK_NEW_SONG 0x8087C5u
#define HOOK_RESTART 0x8087D1u
#define UPLOAD_SONG 0x8087C1u  /* STA $7EFFFD; LDY #$FA; JMP $86C6 */
#define ENQUEUE_STOP 0x808879u /* SEP #$30; LDA #$F0; fila (A, Y) */
#define OUR_PARAM 0xA5

#define RAM_SONG 0xFFFD    /* $7EFFFD: música no SPC */
#define RAM_QUEUE 0x0B72   /* comando, parâmetro (16 entradas) */
#define RAM_QUEUE_WR 0x0BA3

static struct {
  bool enabled;
  bool spc_stale; /* o SPC não tem a música de $7EFFFD (não foi enviada) */
  int track_of[256];
  int queue_last;
} S;

static int track_for(int song) { return S.track_of[song & 0xFF]; }

static bool use_pcm(int song) {
  return S.enabled && track_for(song) > 0 && msu_pcm_track_exists(track_for(song));
}

/* Numeração dos pacotes MSU-1 do X1: as músicas são os blocos $10 a $30 da
 * tabela em $898000, e a faixa é a música menos $10 ($11 é a faixa 1, $30 a
 * 32). Conferido pelo som contra um pacote real em 14 músicas
 * (docs/context/mmx1-som.md). A $10 (abertura, antes do título) não tem faixa
 * e fica no SPC. */
static int default_track(int song) { return song >= 0x11 && song <= 0x30 ? song - 0x10 : 0; }

static bool on_new_song(SnesHookCpu *c, void *user) {
  (void)user;
  int song = snes_hook_a(c) & 0xFF;
  if (!use_pcm(song)) {
    msu_pcm_stop();
    S.spc_stale = false; /* o código segue e manda o bloco */
    return false;
  }
  msu_pcm_play(track_for(song));
  S.spc_stale = true;
  snes_hook_set_y(c, OUR_PARAM);
  snes_hook_jump(c, ENQUEUE_STOP);
  return true;
}

static bool on_restart(SnesHookCpu *c, void *user) {
  (void)user;
  int song = snes_frame_wram()[RAM_SONG];
  if (use_pcm(song)) {
    msu_pcm_play(track_for(song));
    snes_hook_set_y(c, OUR_PARAM);
    snes_hook_jump(c, ENQUEUE_STOP);
    return true;
  }
  msu_pcm_stop();
  if (S.spc_stale) { /* o SPC tem outra música: manda o bloco desta */
    snes_hook_set_a8(c, (uint8_t)song);
    snes_hook_jump(c, UPLOAD_SONG);
    S.spc_stale = false;
    return true;
  }
  return false;
}

void mmx1_msu_init(const Options *o, const char *default_dir) {
  memset(&S, 0, sizeof(S));
  S.queue_last = -1;
  for (int i = 0; i < 256; i++) {
    char key[64];
    snprintf(key, sizeof(key), "mmx1.msu1.track.%02X", i);
    S.track_of[i] = options_get_int(o, key, default_track(i));
  }
  msu_pcm_set_location(options_get(o, "mmx1.msu1.dir", default_dir), options_get(o, "mmx1.msu1.prefix", "mmx1"));
  msu_pcm_set_volume(options_get_int(o, "mmx1.msu1.volume", 80));
  S.enabled = options_get_bool(o, "mmx1.msu1", false);
  snes_hooks_add(HOOK_NEW_SONG, on_new_song, NULL);
  snes_hooks_add(HOOK_RESTART, on_restart, NULL);
}

void mmx1_msu_set_enabled(bool on) {
  S.enabled = on;
  if (!on) msu_pcm_stop();
}

void mmx1_msu_set_volume(int percent) { msu_pcm_set_volume(percent); }

void mmx1_msu_after_frame(void) {
  const uint8_t *ram = snes_frame_wram();
  if (!ram) return;
  int wr = ram[RAM_QUEUE_WR] & 0x1E;
  if (S.queue_last < 0) S.queue_last = wr;
  while (S.queue_last != wr) {
    uint8_t cmd = ram[RAM_QUEUE + S.queue_last], param = ram[RAM_QUEUE + S.queue_last + 1];
    S.queue_last = (S.queue_last + 2) & 0x1E;
    if (!msu_pcm_playing()) continue;
    if (cmd == 0xF6) /* fade da música; $04 leva uns 100 quadros no SPC */
      msu_pcm_fade_out(param ? param * 24 : 1);
    else if (cmd == 0xF0 && param != OUR_PARAM) /* o jogo parou a música */
      msu_pcm_stop();
  }
}

bool mmx1_msu_spc_stale(void) { return S.spc_stale; }

void mmx1_msu_after_load(bool spc_stale) {
  S.queue_last = -1;
  msu_pcm_stop();
  S.spc_stale = spc_stale;
  /* Gravado com a música no MSU-1: o SPC está calado, então a faixa volta
   * (do começo). Sem a faixa agora, fica em silêncio até a próxima música,
   * quando on_restart ou on_new_song mandam o bloco ao SPC. Gravado com a
   * música no SPC, ela continua lá. */
  if (spc_stale) {
    const uint8_t *ram = snes_frame_wram();
    int song = ram ? ram[RAM_SONG] : 0;
    if (use_pcm(song)) msu_pcm_play(track_for(song));
  }
}

/*
 * MSU-1 dos jogos da série X no SNES (ver mmx_msu.h e
 * docs/context/mmx1-som.md; os endereços abaixo são os do X1).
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
#include "mmx_msu.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio/msu_pcm.h"
#include "snes_frame.h"
#include "snes_hooks.h"

#define OUR_PARAM 0xA5

#define RAM_SONG 0xFFFD    /* $7EFFFD: música no SPC */

static const MmxMsuGame *s_game;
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

/* Numeração dos pacotes MSU-1: a faixa é a música menos uma constante. A
 * música da abertura do X1 ($10) não tem faixa e fica no SPC. */
static int default_track(int song) {
  return song >= s_game->first_song && song <= s_game->last_song ? song - s_game->track_base : 0;
}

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
  snes_hook_jump(c, s_game->enqueue_stop);
  return true;
}

static bool on_restart(SnesHookCpu *c, void *user) {
  (void)user;
  int song = snes_frame_wram()[RAM_SONG];
  if (use_pcm(song)) {
    msu_pcm_play(track_for(song));
    snes_hook_set_y(c, OUR_PARAM);
    snes_hook_jump(c, s_game->enqueue_stop);
    return true;
  }
  msu_pcm_stop();
  if (S.spc_stale) { /* o SPC tem outra música: manda o bloco desta */
    snes_hook_set_a8(c, (uint8_t)song);
    snes_hook_jump(c, s_game->upload_song);
    S.spc_stale = false;
    return true;
  }
  return false;
}

/* MMX_SCENE_FORCE=XX (hexadecimal): toda cena toca a música da cena XX
 * (conferência da numeração das faixas). */
static bool on_scene(SnesHookCpu *c, void *user) {
  (void)user;
  snes_hook_set_a8(c, (uint8_t)strtoul(getenv("MMX_SCENE_FORCE"), NULL, 16));
  return false;
}

void mmx_msu_init(const MmxMsuGame *game, const Options *o, const char *default_dir) {
  s_game = game;
  memset(&S, 0, sizeof(S));
  S.queue_last = -1;
  for (int i = 0; i < 256; i++) {
    char key[64];
    snprintf(key, sizeof(key), "%s.msu1.track.%02X", game->id, i);
    S.track_of[i] = options_get_int(o, key, default_track(i));
  }
  char dir[64], prefix[64], volume[64], on[64];
  snprintf(dir, sizeof(dir), "%s.msu1.dir", game->id);
  snprintf(prefix, sizeof(prefix), "%s.msu1.prefix", game->id);
  snprintf(volume, sizeof(volume), "%s.msu1.volume", game->id);
  snprintf(on, sizeof(on), "%s.msu1", game->id);
  msu_pcm_set_location(options_get(o, dir, default_dir), options_get(o, prefix, game->id));
  msu_pcm_set_volume(options_get_int(o, volume, 80));
  S.enabled = options_get_bool(o, on, false);
  snes_hooks_add(game->hook_new_song, on_new_song, NULL);
  snes_hooks_add(game->hook_restart, on_restart, NULL);
  if (getenv("MMX_SCENE_FORCE")) snes_hooks_add(game->play_scene, on_scene, NULL);
}

void mmx_msu_set_enabled(bool on) {
  S.enabled = on;
  if (!on) msu_pcm_stop();
}

void mmx_msu_after_frame(void) {
  const uint8_t *ram = snes_frame_wram();
  if (!ram || !s_game) return;
  int wr = ram[s_game->ram_queue_wr] & 0x1E;
  if (S.queue_last < 0) S.queue_last = wr;
  while (S.queue_last != wr) {
    uint8_t cmd = ram[s_game->ram_queue + S.queue_last], param = ram[s_game->ram_queue + S.queue_last + 1];
    S.queue_last = (S.queue_last + 2) & 0x1E;
    if (!msu_pcm_playing()) continue;
    if (cmd == 0xF6) /* fade da música; $04 leva uns 100 quadros no SPC */
      msu_pcm_fade_out(param ? param * 24 : 1);
    else if (cmd == 0xF0 && param != OUR_PARAM) /* o jogo parou a música */
      msu_pcm_stop();
  }
}

bool mmx_msu_spc_stale(void) { return S.spc_stale; }

void mmx_msu_after_load(bool spc_stale) {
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

void mmx_msu_rewind(bool spc_stale) {
  msu_pcm_set_paused(true);
  S.spc_stale = spc_stale;
  S.queue_last = -1;
}

void mmx_msu_rewind_end(void) {
  const uint8_t *ram = snes_frame_wram();
  int song = ram ? ram[RAM_SONG] : 0;
  msu_pcm_set_paused(false);
  bool same = S.spc_stale && msu_pcm_playing() && !msu_pcm_fading() && msu_pcm_current() == track_for(song);
  if (!same) mmx_msu_after_load(S.spc_stale);
}

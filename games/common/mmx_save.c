/* Salvamento automático do X1, do X2 e do X3: ver mmx_save.h. */
#include "mmx_save.h"

#include <stdio.h>
#include <string.h>

#include "app/progress.h"
#include "snes_frame.h"
#include "snes_hooks.h"

/* Reinício para carregar: no começo da tarefa principal, logo depois de
 * ligar o som, o resto é a abertura (logo, título). Desvia para o fim da
 * senha aceita (desmonta o título e chama a tela da senha; depois, a seleção
 * de fases). A tela da senha é pulada e o progresso é escrito no lugar
 * dela. */
static const MmxSaveGame *s_game;
static char s_path[1100];
static bool s_auto;
static bool s_pending; /* carregamento armado: o próximo boot vai para a seleção */
static uint8_t s_load[MMX_SAVE_MAX_FIELDS]; /* o que o carregamento escreve */
static uint8_t s_last[MMX_SAVE_MAX_FIELDS]; /* do quadro anterior */
static bool s_last_valid; /* s_last é de um quadro com o modo 2 */

static ProgressFile file(void) {
  return (ProgressFile){s_game->id, s_game->field_count, s_game->fields, s_game->keeps};
}

bool mmx_save_peek(uint8_t *v) {
  if (!s_game) return false;
  ProgressFile f = file();
  return progress_read(&f, s_path, v);
}

static bool on_wait(SnesHookCpu *c, void *user) {
  (void)user;
  if (s_pending) snes_hook_set_a8(c, 1);
  return false;
}

static bool on_logo(SnesHookCpu *c, void *user) {
  (void)user;
  if (!s_pending) return false;
  snes_hook_jump(c, s_game->logo_exit);
  return true;
}

static bool on_title(SnesHookCpu *c, void *user) {
  (void)user;
  if (!s_pending) return false;
  snes_hook_jump(c, s_game->password_accepted);
  return true;
}

static bool on_password_screen(SnesHookCpu *c, void *user) {
  (void)user;
  if (!s_pending) return false;
  s_pending = false;
  s_game->write(snes_frame_wram(), s_load);
  snes_hook_jump(c, s_game->after_password_screen);
  return true;
}

void mmx_save_init(const MmxSaveGame *game, const char *path) {
  s_game = game;
  snprintf(s_path, sizeof(s_path), "%s", path);
  s_pending = false;
  s_last_valid = false;
  snes_hooks_add(game->hook_wait, on_wait, NULL);
  snes_hooks_add(game->hook_logo, on_logo, NULL);
  snes_hooks_add(game->hook_title, on_title, NULL);
  snes_hooks_add(game->hook_password_screen, on_password_screen, NULL);
}

void mmx_save_set_auto(bool on) { s_auto = on; }

bool mmx_save_exists(void) {
  uint8_t v[MMX_SAVE_MAX_FIELDS];
  return mmx_save_peek(v);
}

int mmx_save_bits(unsigned v) {
  int n = 0;
  for (; v; v >>= 1) n += v & 1;
  return n;
}

bool mmx_save_after_frame(void) {
  const uint8_t *r = snes_frame_wram();
  if (!r || !s_game) return false;
  /* Só com o modo 2 (seleção de fases e fases) nos dois quadros: o jogo novo
   * zera o progresso e a senha o escreve com o modo 0, e isso não é gravado. */
  if (r[s_game->ram_mode] != 2) {
    s_last_valid = false;
    return false;
  }
  uint8_t v[MMX_SAVE_MAX_FIELDS] = {0};
  s_game->read(r, v);
  bool changed = s_last_valid && memcmp(v, s_last, sizeof(v)) != 0;
  memcpy(s_last, v, sizeof(v));
  s_last_valid = true;
  if (!changed || !s_auto || !s_path[0]) return false;
  ProgressFile f = file();
  return progress_write(&f, s_path, v);
}

bool mmx_save_load(void) {
  if (!mmx_save_peek(s_load)) return false;
  s_pending = true;
  s_last_valid = false;
  return true;
}

void mmx_save_load_values(const uint8_t *v) {
  memcpy(s_load, v, sizeof(s_load));
  s_pending = true;
  s_last_valid = false;
}

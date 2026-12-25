/* Salvamento automático do X1, do X2 e do X3: ver mmx_save.h. */
#include "mmx_save.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "snes_frame.h"
#include "snes_hooks.h"
#include "util/fs.h"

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

/* a tem tudo o que b tem? */
static bool contains(const uint8_t *a, const uint8_t *b) {
  for (int i = 0; i < s_game->field_count; i++) {
    uint8_t want = b[i] & s_game->keeps[i];
    if ((a[i] & want) != want) return false;
  }
  return true;
}

static void magic(char *text, size_t n) { snprintf(text, n, "maverick-hub %s progresso 1", s_game->id); }

static bool save_file(const uint8_t *v) {
  char text[512], tmp[1110];
  magic(text, sizeof(text));
  size_t n = strlen(text);
  text[n++] = '\n';
  for (int i = 0; i < s_game->field_count; i++)
    n += (size_t)snprintf(text + n, sizeof(text) - n, "%s=%02X\n", s_game->fields[i], v[i]);
  snprintf(tmp, sizeof(tmp), "%s.tmp", s_path);
  if (!fs_write_all(tmp, text, n)) return false;
  return fs_rename(tmp, s_path);
}

bool mmx_save_peek(uint8_t *v) {
  if (!s_game || !s_path[0]) return false;
  size_t size;
  uint8_t *data = fs_read_all(s_path, &size, 4096);
  if (!data) return false;
  char text[4097], head[64], key[40];
  memcpy(text, data, size);
  text[size] = 0;
  free(data);
  magic(head, sizeof(head));
  if (strncmp(text, head, strlen(head)) != 0) return false;
  for (int i = 0; i < s_game->field_count; i++) {
    unsigned x;
    int len = snprintf(key, sizeof(key), "\n%s=", s_game->fields[i]);
    const char *s = strstr(text, key);
    if (!s || sscanf(s + len, "%x", &x) != 1) return false;
    v[i] = (uint8_t)x;
  }
  return true;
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
  /* Um jogo novo (ou outra senha) não apaga o progresso que tinha mais
   * coisa: o arquivo anterior vira .bak antes de ser trocado. */
  uint8_t old[MMX_SAVE_MAX_FIELDS];
  if (mmx_save_peek(old) && !contains(v, old)) {
    char bak[1110];
    snprintf(bak, sizeof(bak), "%s.bak", s_path);
    fs_copy_file(s_path, bak);
  }
  if (!save_file(v)) {
    fprintf(stderr, "%s: não deu para gravar o salvamento em %s\n", s_game->id, s_path);
    return false;
  }
  fprintf(stderr, "%s: progresso gravado (", s_game->id);
  for (int i = 0; i < s_game->field_count; i++)
    fprintf(stderr, "%s%s=%02X", i ? " " : "", s_game->fields[i], v[i]);
  fprintf(stderr, ")\n");
  return true;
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

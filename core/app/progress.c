/* Arquivo do salvamento automático: ver progress.h. */
#include "app/progress.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "util/fs.h"

#define MAX_TEXT 8192

static void magic(const ProgressFile *f, char *text, size_t n) {
  snprintf(text, n, "maverick-hub %s progresso 1", f->id);
}

bool progress_read(const ProgressFile *f, const char *path, uint8_t *v) {
  if (!path[0]) return false;
  size_t size;
  uint8_t *data = fs_read_all(path, &size, MAX_TEXT);
  if (!data) return false;
  char text[MAX_TEXT + 1], head[64], key[40];
  memcpy(text, data, size);
  text[size] = 0;
  free(data);
  magic(f, head, sizeof(head));
  if (strncmp(text, head, strlen(head)) != 0) return false;
  for (int i = 0; i < f->count; i++) {
    unsigned x;
    int len = snprintf(key, sizeof(key), "\n%s=", f->names[i]);
    const char *s = strstr(text, key);
    if (!s || sscanf(s + len, "%x", &x) != 1) return false;
    v[i] = (uint8_t)x;
  }
  return true;
}

/* a tem tudo o que b tem? */
static bool contains(const ProgressFile *f, const uint8_t *a, const uint8_t *b) {
  for (int i = 0; i < f->count; i++) {
    uint8_t want = b[i] & f->keeps[i];
    if ((a[i] & want) != want) return false;
  }
  return true;
}

bool progress_write(const ProgressFile *f, const char *path, const uint8_t *v) {
  if (!path[0]) return false;
  /* Um jogo novo (ou outra senha) não apaga o progresso que tinha mais
   * coisa: o arquivo anterior vira .bak antes de ser trocado. */
  uint8_t old[PROGRESS_MAX_FIELDS];
  char side[1210];
  if (progress_read(f, path, old) && !contains(f, v, old)) {
    snprintf(side, sizeof(side), "%s.bak", path);
    fs_copy_file(path, side);
  }
  char text[MAX_TEXT];
  magic(f, text, sizeof(text));
  size_t n = strlen(text);
  text[n++] = '\n';
  for (int i = 0; i < f->count; i++)
    n += (size_t)snprintf(text + n, sizeof(text) - n, "%s=%02X\n", f->names[i], v[i]);
  snprintf(side, sizeof(side), "%s.tmp", path);
  if (!fs_write_all(side, text, n) || !fs_rename(side, path)) {
    fprintf(stderr, "%s: não deu para gravar o salvamento em %s\n", f->id, path);
    return false;
  }
  fprintf(stderr, "%s: progresso gravado (", f->id);
  for (int i = 0; i < f->count && i < 48; i++) fprintf(stderr, "%s%s=%02X", i ? " " : "", f->names[i], v[i]);
  fprintf(stderr, "%s)\n", f->count > 48 ? "..." : "");
  return true;
}

/* Controle por script: ver pad_script.h. */
#include "pad_script.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct PadStep {
  int from, to;
  uint32_t mask;
} PadStep;

static PadStep *s_steps;
static int s_count, s_cap;

static bool is_sep(char c) { return c == ' ' || c == ',' || c == '\t' || c == '\r' || c == '\n'; }

static bool push_step(int from, int to, uint32_t mask) {
  if (s_count == s_cap) {
    int cap = s_cap ? s_cap * 2 : 256;
    PadStep *n = (PadStep *)realloc(s_steps, (size_t)cap * sizeof(PadStep));
    if (!n) return false;
    s_steps = n;
    s_cap = cap;
  }
  s_steps[s_count].from = from;
  s_steps[s_count].to = to;
  s_steps[s_count].mask = mask;
  s_count++;
  return true;
}

bool pad_script_parse(const char *p, const char *const *names, int count) {
  while (p && *p) {
    if (is_sep(*p)) {
      p++;
      continue;
    }
    if (*p == '#') {
      while (*p && *p != '\n') p++;
      continue;
    }
    const char *step = p;
    char *end;
    long from = strtol(p, &end, 10), to = -1;
    if (end == p || from < 1) goto bad;
    p = end;
    if (*p == '-') {
      to = strtol(p + 1, &end, 10);
      if (end == p + 1 || to < from) goto bad;
      p = end;
    }
    if (*p++ != ':') goto bad;
    uint32_t mask = 0;
    for (;;) {
      size_t len = 0;
      while (p[len] && p[len] != '+' && !is_sep(p[len]) && p[len] != '#') len++;
      int btn = -1;
      for (int i = 0; i < count; i++)
        if (strlen(names[i]) == len && strncmp(names[i], p, len) == 0) btn = i;
      if (btn < 0) {
        fprintf(stderr, "pad_script: botão desconhecido '%.*s'\n", (int)len, p);
        return false;
      }
      mask |= 1u << btn;
      p += len;
      if (*p != '+') break;
      p++;
    }
    if (!push_step((int)from, to < 0 ? (int)from + 3 : (int)to, mask)) {
      fprintf(stderr, "pad_script: sem memória\n");
      return false;
    }
    continue;
  bad:
    fprintf(stderr, "pad_script: passo inválido perto de '%.20s'\n", step);
    return false;
  }
  return true;
}

bool pad_script_load(const char *path, const char *const *names, int count) {
  FILE *f = fopen(path, "rb");
  if (!f) {
    fprintf(stderr, "pad_script: não foi possível ler %s\n", path);
    return false;
  }
  fseek(f, 0, SEEK_END);
  long size = ftell(f);
  fseek(f, 0, SEEK_SET);
  char *text = (char *)malloc((size_t)size + 1);
  bool ok = text && fread(text, 1, (size_t)size, f) == (size_t)size;
  fclose(f);
  if (ok) {
    text[size] = 0;
    ok = pad_script_parse(text, names, count);
  }
  free(text);
  return ok;
}

int pad_script_count(void) { return s_count; }

uint32_t pad_script_held(int frame) {
  uint32_t held = 0;
  for (int i = 0; i < s_count; i++)
    if (frame >= s_steps[i].from && frame <= s_steps[i].to) held |= s_steps[i].mask;
  return held;
}

/* Opções do hub: ver options.h. */
#include "options.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Entry {
  char *key;
  char *value;
} Entry;

struct Options {
  Entry *e;
  int n, cap;
};

static char *dup_range(const char *s, size_t len) {
  char *d = (char *)malloc(len + 1);
  if (!d) return NULL;
  memcpy(d, s, len);
  d[len] = 0;
  return d;
}

static void trim(const char **s, size_t *len) {
  while (*len && isspace((unsigned char)**s)) (*s)++, (*len)--;
  while (*len && isspace((unsigned char)(*s)[*len - 1])) (*len)--;
}

Options *options_create(void) { return (Options *)calloc(1, sizeof(Options)); }

void options_free(Options *o) {
  if (!o) return;
  for (int i = 0; i < o->n; i++) {
    free(o->e[i].key);
    free(o->e[i].value);
  }
  free(o->e);
  free(o);
}

static Entry *find(const Options *o, const char *key) {
  for (int i = 0; i < o->n; i++)
    if (strcmp(o->e[i].key, key) == 0) return &o->e[i];
  return NULL;
}

void options_set(Options *o, const char *key, const char *value) {
  Entry *e = find(o, key);
  char *v = dup_range(value, strlen(value));
  if (!v) return;
  if (e) {
    free(e->value);
    e->value = v;
    return;
  }
  if (o->n == o->cap) {
    int cap = o->cap ? o->cap * 2 : 32;
    Entry *ne = (Entry *)realloc(o->e, (size_t)cap * sizeof(Entry));
    if (!ne) {
      free(v);
      return;
    }
    o->e = ne;
    o->cap = cap;
  }
  o->e[o->n].key = dup_range(key, strlen(key));
  o->e[o->n].value = v;
  if (!o->e[o->n].key) {
    free(v);
    return;
  }
  o->n++;
}

void options_set_int(Options *o, const char *key, int value) {
  char buf[32];
  snprintf(buf, sizeof(buf), "%d", value);
  options_set(o, key, buf);
}

void options_set_bool(Options *o, const char *key, bool value) { options_set(o, key, value ? "on" : "off"); }

bool options_parse_assignment(Options *o, const char *text) {
  const char *eq = strchr(text, '=');
  if (!eq) return false;
  const char *k = text, *v = eq + 1;
  size_t klen = (size_t)(eq - text), vlen = strlen(v);
  trim(&k, &klen);
  trim(&v, &vlen);
  if (!klen) return false;
  char *key = dup_range(k, klen), *value = dup_range(v, vlen);
  if (key && value) options_set(o, key, value);
  free(key);
  free(value);
  return true;
}

bool options_load(Options *o, const char *path) {
  FILE *f = fopen(path, "r");
  if (!f) return true;
  char line[1024];
  int lineno = 0;
  while (fgets(line, sizeof(line), f)) {
    lineno++;
    const char *s = line;
    size_t len = strlen(s);
    trim(&s, &len);
    if (!len || *s == '#' || *s == ';') continue;
    char *copy = dup_range(s, len);
    if (!copy) break;
    if (!options_parse_assignment(o, copy))
      fprintf(stderr, "options: %s:%d: linha sem '=' ignorada\n", path, lineno);
    free(copy);
  }
  fclose(f);
  return true;
}

static int cmp_entry(const void *a, const void *b) {
  return strcmp(((const Entry *)a)->key, ((const Entry *)b)->key);
}

bool options_save(const Options *o, const char *path) {
  FILE *f = fopen(path, "w");
  if (!f) return false;
  Entry *sorted = (Entry *)malloc((size_t)(o->n ? o->n : 1) * sizeof(Entry));
  if (!sorted) {
    fclose(f);
    return false;
  }
  memcpy(sorted, o->e, (size_t)o->n * sizeof(Entry));
  qsort(sorted, (size_t)o->n, sizeof(Entry), cmp_entry);
  fprintf(f, "# Opções do Maverick Hub. Chave ausente = padrão (jogo original).\n");
  for (int i = 0; i < o->n; i++) fprintf(f, "%s = %s\n", sorted[i].key, sorted[i].value);
  free(sorted);
  return fclose(f) == 0;
}

const char *options_get(const Options *o, const char *key, const char *def) {
  const Entry *e = o ? find(o, key) : NULL;
  return e ? e->value : def;
}

int options_get_int(const Options *o, const char *key, int def) {
  const char *v = options_get(o, key, NULL);
  if (!v) return def;
  char *end;
  long n = strtol(v, &end, 10);
  return end != v && !*end ? (int)n : def;
}

static bool ieq(const char *a, const char *b) {
  for (; *a && *b; a++, b++)
    if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
  return !*a && !*b;
}

bool options_get_bool(const Options *o, const char *key, bool def) {
  const char *v = options_get(o, key, NULL);
  if (!v) return def;
  if (ieq(v, "on") || ieq(v, "true") || ieq(v, "1") || ieq(v, "yes") || ieq(v, "sim")) return true;
  if (ieq(v, "off") || ieq(v, "false") || ieq(v, "0") || ieq(v, "no") || ieq(v, "nao") ||
      ieq(v, "não"))
    return false;
  return def;
}

int options_get_choice(const Options *o, const char *key, const char *const *choices, int def) {
  const char *v = options_get(o, key, NULL);
  if (!v) return def;
  for (int i = 0; choices[i]; i++)
    if (ieq(v, choices[i])) return i;
  return def;
}

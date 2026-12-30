#include "mods/mods.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mods/patch.h"
#include "util/fs.h"

static bool ends_with_ci(const char *s, const char *suffix) {
  size_t a = strlen(s), b = strlen(suffix);
  if (b > a) return false;
  for (size_t i = 0; i < b; i++)
    if (tolower((unsigned char)s[a - b + i]) != tolower((unsigned char)suffix[i])) return false;
  return true;
}

static bool is_patch_name(const char *name, bool disc) {
  if (disc) return ends_with_ci(name, ".ppf") || ends_with_ci(name, ".xdelta") || ends_with_ci(name, ".xdelta3");
  return ends_with_ci(name, ".ips") || ends_with_ci(name, ".bps");
}

/* Confere o começo do arquivo. */
static bool is_patch_file(const char *path, bool disc) {
  FILE *f = fs_fopen(path, "rb");
  if (!f) return false;
  uint8_t head[32];
  size_t n = fread(head, 1, sizeof(head), f);
  fclose(f);
  PatchFormat kind = patch_detect(head, n);
  if (disc) return kind == PATCH_FORMAT_PPF || kind == PATCH_FORMAT_XDELTA;
  return kind == PATCH_FORMAT_IPS || kind == PATCH_FORMAT_BPS;
}

/* --- faixas ----------------------------------------------------------------- */

#define MAX_PREFIXES 8

typedef struct TrackScan {
  char prefix[MAX_PREFIXES][128];
  int count[MAX_PREFIXES];
  int n;
} TrackScan;

static bool scan_track(const char *name, bool is_dir, void *user) {
  TrackScan *t = user;
  if (is_dir || !ends_with_ci(name, ".pcm")) return true;
  size_t len = strlen(name) - 4;
  size_t dash = len;
  while (dash > 0 && name[dash - 1] != '-') dash--;
  if (dash == 0 || dash == len) return true; /* sem "-<n>" */
  for (size_t i = dash; i < len; i++)
    if (!isdigit((unsigned char)name[i])) return true;
  size_t plen = dash - 1;
  if (plen == 0 || plen >= sizeof(t->prefix[0])) return true;
  for (int i = 0; i < t->n; i++)
    if (strlen(t->prefix[i]) == plen && memcmp(t->prefix[i], name, plen) == 0) {
      t->count[i]++;
      return true;
    }
  if (t->n == MAX_PREFIXES) return true;
  memcpy(t->prefix[t->n], name, plen);
  t->prefix[t->n][plen] = 0;
  t->count[t->n++] = 1;
  return true;
}

static bool tracks_here(const char *dir, char *prefix, size_t prefix_n, int *tracks) {
  TrackScan t;
  memset(&t, 0, sizeof(t));
  fs_list(dir, scan_track, &t);
  int best = -1;
  for (int i = 0; i < t.n; i++)
    if (best < 0 || t.count[i] > t.count[best]) best = i;
  if (best < 0) return false;
  snprintf(prefix, prefix_n, "%s", t.prefix[best]);
  *tracks = t.count[best];
  return true;
}

typedef struct SubFind {
  const char *dir;
  char *track_dir;
  size_t track_dir_n;
  char *prefix;
  size_t prefix_n;
  int *tracks;
  bool found;
} SubFind;

static bool find_sub_tracks(const char *name, bool is_dir, void *user) {
  SubFind *s = user;
  if (!is_dir) return true;
  char sub[1024];
  fs_join(sub, sizeof(sub), s->dir, name);
  if (!tracks_here(sub, s->prefix, s->prefix_n, s->tracks)) return true;
  snprintf(s->track_dir, s->track_dir_n, "%s", sub);
  s->found = true;
  return false;
}

bool mods_find_tracks(const char *dir, char *track_dir, size_t track_dir_n, char *prefix, size_t prefix_n,
                      int *tracks) {
  if (tracks_here(dir, prefix, prefix_n, tracks)) {
    snprintf(track_dir, track_dir_n, "%s", dir);
    return true;
  }
  SubFind s = {dir, track_dir, track_dir_n, prefix, prefix_n, tracks, false};
  fs_list(dir, find_sub_tracks, &s);
  return s.found;
}

/* --- lista ------------------------------------------------------------------ */

static Mod *push(ModList *l) {
  if (l->count == l->cap) {
    int nc = l->cap ? l->cap * 2 : 16;
    Mod *n = realloc(l->items, (size_t)nc * sizeof(Mod));
    if (!n) return NULL;
    l->items = n;
    l->cap = nc;
  }
  Mod *m = &l->items[l->count++];
  memset(m, 0, sizeof(*m));
  return m;
}

static void strip_ext(char *s) {
  char *dot = strrchr(s, '.');
  if (dot && dot != s) *dot = 0;
}

typedef struct ScanCtx {
  ModList *out;
  const char *root;
  const char *mod_dir;  /* pasta do mod sendo lida (absoluta) */
  const char *mod_id;   /* id dela ("Pacote" ou "Pacote/sub") */
  const char *mod_name; /* nome dela */
  int depth;
  bool disc;
} ScanCtx;

static bool scan_mod_patch(const char *name, bool is_dir, void *user) {
  ScanCtx *c = user;
  char path[1024];
  fs_join(path, sizeof(path), c->mod_dir, name);
  if (is_dir) {
    if (c->depth > 0) return true;
    char id[256], sub_name[128];
    snprintf(id, sizeof(id), "%s/%s", c->mod_id, name);
    snprintf(sub_name, sizeof(sub_name), "%s", c->mod_name);
    ScanCtx sub = {c->out, c->root, path, id, sub_name, c->depth + 1, c->disc};
    fs_list(path, scan_mod_patch, &sub);
    return true;
  }
  if (!is_patch_name(name, c->disc) || !is_patch_file(path, c->disc)) return true;
  Mod *m = push(c->out);
  if (!m) return false;
  m->kind = MOD_PATCH;
  snprintf(m->id, sizeof(m->id), "%s/%s", c->mod_id, name);
  char stem[128];
  snprintf(stem, sizeof(stem), "%s", name);
  strip_ext(stem);
  snprintf(m->name, sizeof(m->name), "%s", c->mod_name);
  /* Mais de um patch na mesma pasta: o nome do arquivo diferencia. */
  m->tracks = 0;
  snprintf(m->prefix, sizeof(m->prefix), "%s", stem);
  snprintf(m->path, sizeof(m->path), "%s", path);
  return true;
}

static bool scan_root(const char *name, bool is_dir, void *user) {
  ScanCtx *c = user;
  if (name[0] == '.') return true;
  char path[1024];
  fs_join(path, sizeof(path), c->root, name);
  if (!is_dir) {
    if (!is_patch_name(name, c->disc) || !is_patch_file(path, c->disc)) return true;
    Mod *m = push(c->out);
    if (!m) return false;
    m->kind = MOD_PATCH;
    snprintf(m->id, sizeof(m->id), "%s", name);
    snprintf(m->name, sizeof(m->name), "%s", name);
    strip_ext(m->name);
    snprintf(m->path, sizeof(m->path), "%s", path);
    return true;
  }
  char track_dir[1024], prefix[128];
  int tracks = 0;
  if (!c->disc && mods_find_tracks(path, track_dir, sizeof(track_dir), prefix, sizeof(prefix), &tracks)) {
    Mod *m = push(c->out);
    if (!m) return false;
    m->kind = MOD_MUSIC;
    snprintf(m->id, sizeof(m->id), "%s", name);
    snprintf(m->name, sizeof(m->name), "%s", name);
    snprintf(m->path, sizeof(m->path), "%s", track_dir);
    snprintf(m->prefix, sizeof(m->prefix), "%s", prefix);
    m->tracks = tracks;
  }
  int first_patch = c->out->count;
  ScanCtx sub = {c->out, c->root, path, name, name, 0, c->disc};
  fs_list(path, scan_mod_patch, &sub);
  /* Os patches de mods usam prefix só durante a leitura (nome do arquivo):
   * com mais de um na pasta, o nome mostrado ganha o do arquivo. */
  int patches = c->out->count - first_patch;
  for (int i = first_patch; i < c->out->count; i++) {
    Mod *m = &c->out->items[i];
    if (patches > 1) {
      char full[128];
      snprintf(full, sizeof(full), "%s: %s", m->name, m->prefix);
      snprintf(m->name, sizeof(m->name), "%s", full);
    }
    m->prefix[0] = 0;
  }
  return true;
}

void mods_scan(const char *root, bool disc, ModList *out) {
  out->count = 0;
  ScanCtx c = {out, root, NULL, NULL, NULL, 0, disc};
  fs_list(root, scan_root, &c);
}

void mods_free(ModList *l) {
  free(l->items);
  memset(l, 0, sizeof(*l));
}

const Mod *mods_find(const ModList *l, ModKind kind, const char *id) {
  if (!id) return NULL;
  for (int i = 0; i < l->count; i++)
    if (l->items[i].kind == kind && strcmp(l->items[i].id, id) == 0) return &l->items[i];
  return NULL;
}

int mods_count(const ModList *l, ModKind kind) {
  int n = 0;
  for (int i = 0; i < l->count; i++)
    if (l->items[i].kind == kind) n++;
  return n;
}

/* --- instalação ------------------------------------------------------------- */

typedef struct PatchFind {
  const char *dir;
  int depth;
  bool disc, found;
} PatchFind;

static bool find_patch(const char *name, bool is_dir, void *user) {
  PatchFind *p = user;
  char path[1024];
  fs_join(path, sizeof(path), p->dir, name);
  if (is_dir) {
    if (p->depth < 1) {
      PatchFind sub = {path, p->depth + 1, p->disc, false};
      fs_list(path, find_patch, &sub);
      p->found = sub.found;
    }
  } else if (is_patch_name(name, p->disc) && is_patch_file(path, p->disc)) {
    p->found = true;
  }
  return !p->found;
}

bool mods_is_candidate(const char *path, bool disc) {
  if (fs_is_dir(path)) {
    char track_dir[1024], prefix[128];
    int tracks;
    if (!disc && mods_find_tracks(path, track_dir, sizeof(track_dir), prefix, sizeof(prefix), &tracks)) return true;
    PatchFind p = {path, 0, disc, false};
    fs_list(path, find_patch, &p);
    return p.found;
  }
  return is_patch_file(path, disc);
}

ModInstall mods_install(const char *root, bool disc, const char *path, bool move, char *name_out, size_t name_n) {
  if (!mods_is_candidate(path, disc)) return MOD_INSTALL_NOT_MOD;
  if (!fs_mkdirs(root)) return MOD_INSTALL_FAILED;
  bool dir = fs_is_dir(path);
  char base[256], stem[256], ext[32] = "";
  fs_basename(path, base, sizeof(base));
  if (!base[0]) snprintf(base, sizeof(base), "mod");
  snprintf(stem, sizeof(stem), "%s", base);
  if (!dir) {
    char *dot = strrchr(stem, '.');
    if (dot && dot != stem && strlen(dot) < sizeof(ext)) {
      snprintf(ext, sizeof(ext), "%s", dot);
      *dot = 0;
    }
  }
  char name[300], dest[1400];
  for (int k = 1; k < 100; k++) {
    if (k == 1) snprintf(name, sizeof(name), "%s%s", stem, ext);
    else snprintf(name, sizeof(name), "%s (%d)%s", stem, k, ext);
    fs_join(dest, sizeof(dest), root, name);
    if (!fs_exists(dest)) break;
  }
  if (fs_exists(dest)) return MOD_INSTALL_FAILED;
  bool ok = move && fs_rename(path, dest);
  if (!ok) {
    ok = dir ? fs_copy_tree(path, dest) : fs_copy_file(path, dest);
    if (!ok) {
      fs_remove_tree(dest);
      return MOD_INSTALL_FAILED;
    }
    if (move) fs_remove_tree(path);
  }
  if (name_out) snprintf(name_out, name_n, "%s", name);
  return MOD_INSTALL_OK;
}

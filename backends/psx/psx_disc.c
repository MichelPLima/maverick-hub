/* Imagem de disco: ver psx_disc.h. */
#include "psx_disc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "util/fs.h"

#define SECTOR 2352
#define CACHE 32 /* setores lidos de uma vez */

struct PsxDisc {
  FILE *f;
  uint32_t sectors;
  uint32_t first, count; /* o que está em cache */
  uint8_t cache[CACHE * SECTOR];
};

static int seek64(FILE *f, int64_t off, int whence) {
#ifdef _WIN32
  return _fseeki64(f, off, whence);
#else
  return fseeko(f, (off_t)off, whence);
#endif
}
static int64_t tell64(FILE *f) {
#ifdef _WIN32
  return _ftelli64(f);
#else
  return (int64_t)ftello(f);
#endif
}

static bool has_ext(const char *path, const char *ext) {
  size_t n = strlen(path), e = strlen(ext);
  if (n < e) return false;
  for (size_t i = 0; i < e; i++) {
    char c = path[n - e + i];
    if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
    if (c != ext[i]) return false;
  }
  return true;
}

bool psx_disc_cue_target(const char *path, char *out, int n) {
  if (!has_ext(path, ".cue")) return false;
  size_t size;
  char *text = (char *)fs_read_all(path, &size, 1 << 16);
  if (!text) return false;
  bool ok = false;
  char *line = (char *)malloc(size + 1);
  if (line) {
    memcpy(line, text, size);
    line[size] = 0;
    char *a = strstr(line, "FILE"), *b = a ? strchr(a, '"') : NULL, *c = b ? strchr(b + 1, '"') : NULL;
    if (c) {
      size_t dir = strlen(path);
      while (dir && path[dir - 1] != '/' && path[dir - 1] != '\\') dir--;
      ok = snprintf(out, (size_t)n, "%.*s%.*s", (int)dir, path, (int)(c - b - 1), b + 1) < n;
    }
  }
  free(line);
  free(text);
  return ok;
}

PsxDisc *psx_disc_open(const char *path) {
  char bin[1024];
  if (psx_disc_cue_target(path, bin, sizeof(bin))) path = bin;
  FILE *f = fs_fopen(path, "rb");
  if (!f) return NULL;
  static const uint8_t sync[12] = {0, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 0};
  uint8_t head[12];
  PsxDisc *d = NULL;
  if (fread(head, 1, 12, f) == 12 && memcmp(head, sync, 12) == 0 && seek64(f, 0, SEEK_END) == 0)
    d = (PsxDisc *)calloc(1, sizeof(*d));
  if (!d) {
    fclose(f);
    return NULL;
  }
  d->f = f;
  d->sectors = (uint32_t)(tell64(f) / SECTOR);
  return d;
}

void psx_disc_close(PsxDisc *d) {
  if (!d) return;
  fclose(d->f);
  free(d);
}

uint32_t psx_disc_sectors(const PsxDisc *d) { return d->sectors; }

bool psx_disc_read(void *user, uint32_t lba, uint8_t *out) {
  PsxDisc *d = (PsxDisc *)user;
  if (!d || lba >= d->sectors) return false;
  if (lba < d->first || lba >= d->first + d->count) {
    uint32_t n = d->sectors - lba < CACHE ? d->sectors - lba : CACHE;
    d->count = 0;
    if (seek64(d->f, (int64_t)lba * SECTOR, SEEK_SET) != 0) return false;
    n = (uint32_t)(fread(d->cache, SECTOR, n, d->f));
    if (!n) return false;
    d->first = lba;
    d->count = n;
  }
  memcpy(out, d->cache + (size_t)(lba - d->first) * SECTOR, SECTOR);
  return true;
}

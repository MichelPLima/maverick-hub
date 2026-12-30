/* Imagem de disco: ver psx_disc.h. */
#include "psx_disc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "launcher/rom_verify.h"
#include "mods/ppf.h"
#include "util/fs.h"

#define SECTOR PSX_SECTOR
#define CACHE 32 /* setores lidos de uma vez */

struct PsxDisc {
  FILE *f;
  char path[1024]; /* do .bin */
  uint32_t sectors;
  uint32_t first, count; /* o que está em cache */
  uint8_t *patch_data;
  PpfPatch *patch;
  PsxDelta *delta;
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

PsxDisc *psx_disc_open(const char *path) {
  char bin[1024];
  if (rom_cue_target(path, bin, sizeof(bin))) path = bin;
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
  snprintf(d->path, sizeof(d->path), "%s", path);
  d->sectors = (uint32_t)(tell64(f) / SECTOR);
  return d;
}

void psx_disc_close(PsxDisc *d) {
  if (!d) return;
  fclose(d->f);
  psx_delta_close(d->delta);
  ppf_free(d->patch);
  free(d->patch_data);
  free(d);
}

static PatchStatus use_delta(PsxDisc *d, const char *path, const char *cache, PatchProgress progress, void *user) {
  if (!cache) return PATCH_BAD_FORMAT;
  PsxDelta *delta = psx_delta_open(cache, d->sectors, path);
  if (!delta) {
    PatchStatus st = psx_delta_build(d->path, path, cache, progress, user);
    if (st != PATCH_OK) return st;
    delta = psx_delta_open(cache, d->sectors, path);
    if (!delta) return PATCH_NO_MEMORY;
  }
  psx_delta_close(d->delta);
  d->delta = delta;
  d->count = 0;
  return PATCH_OK;
}

static bool is_xdelta(const char *path) {
  FILE *f = fs_fopen(path, "rb");
  uint8_t head[8];
  bool yes = f && fread(head, 1, sizeof(head), f) == sizeof(head) &&
             patch_detect(head, sizeof(head)) == PATCH_FORMAT_XDELTA;
  if (f) fclose(f);
  return yes;
}

PatchStatus psx_disc_patch(PsxDisc *d, const char *path, const char *cache, PatchProgress progress, void *user) {
  if (is_xdelta(path)) return use_delta(d, path, cache, progress, user);
  size_t size = 0;
  uint8_t *data = fs_read_all(path, &size, 256u << 20);
  PpfPatch *patch = data ? ppf_open(data, size) : NULL;
  PatchStatus st = patch ? PATCH_OK : PATCH_BAD_FORMAT;
  if (patch) {
    uint64_t at;
    const uint8_t *original = ppf_original(patch, &at);
    uint8_t block[PPF_BLOCK];
    if (ppf_end(patch) > (uint64_t)d->sectors * SECTOR ||
        (original && (seek64(d->f, (int64_t)at, SEEK_SET) != 0 || fread(block, 1, PPF_BLOCK, d->f) != PPF_BLOCK ||
                      memcmp(block, original, PPF_BLOCK) != 0)))
      st = PATCH_WRONG_SOURCE;
  }
  if (st != PATCH_OK) {
    ppf_free(patch);
    free(data);
    return st;
  }
  ppf_free(d->patch);
  free(d->patch_data);
  d->patch = patch;
  d->patch_data = data;
  d->count = 0;
  return PATCH_OK;
}

uint32_t psx_disc_sectors(const PsxDisc *d) { return d->delta ? psx_delta_sectors(d->delta) : d->sectors; }

bool psx_disc_read(void *user, uint32_t lba, uint8_t *out) {
  PsxDisc *d = (PsxDisc *)user;
  if (!d || lba >= psx_disc_sectors(d)) return false;
  if (lba < d->first || lba >= d->first + d->count) {
    uint32_t n = CACHE;
    d->count = 0;
    if (d->delta) {
      n = psx_delta_read(d->delta, d->f, lba, n, d->cache);
    } else {
      if (n > d->sectors - lba) n = d->sectors - lba;
      if (seek64(d->f, (int64_t)lba * SECTOR, SEEK_SET) != 0) return false;
      n = (uint32_t)(fread(d->cache, SECTOR, n, d->f));
    }
    if (!n) return false;
    if (d->patch) ppf_apply(d->patch, (uint64_t)lba * SECTOR, d->cache, (size_t)n * SECTOR);
    d->first = lba;
    d->count = n;
  }
  memcpy(out, d->cache + (size_t)(lba - d->first) * SECTOR, SECTOR);
  return true;
}

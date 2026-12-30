/*
 * Arquivo: cabeçalho (Header), um número por setor e os setores novos. Nos
 * dois bits de cima do número está o que fazer; nos outros, um setor do
 * original ou a ordem entre os novos. O cabeçalho é gravado por último: um
 * arquivo interrompido não vale.
 */
#include "psx_delta.h"

#include <stdlib.h>
#include <string.h>

#include "mods/vcdiff.h"
#include "util/fs.h"

enum { FROM_SOURCE, FROM_SOURCE_EDC, FROM_FILE };
#define KIND(v) ((v) >> 30)
#define INDEX(v) ((v) & 0x3FFFFFFFu)
#define PATCH_MAX (512u << 20)
#define SECTORS_MAX (100 * 60 * 75) /* nenhum disco passa de 100 minutos */

typedef struct Header {
  char magic[8];
  uint32_t source_sectors, sectors, patch_size, patch_crc;
} Header;
static const char k_magic[8] = "MMXDLT1";

struct PsxDelta {
  FILE *f;
  uint32_t sectors;
  uint32_t *map;
};

static int seek64(FILE *f, int64_t off) {
#ifdef _WIN32
  return _fseeki64(f, off, SEEK_SET);
#else
  return fseeko(f, (off_t)off, SEEK_SET);
#endif
}

/* O bastante para reconhecer o patch sem ler tudo: tamanho e pontas. */
static bool fingerprint(const char *path, Header *h) {
  enum { END = 1 << 20 };
  FILE *f = fs_fopen(path, "rb");
  uint8_t *b = (uint8_t *)malloc(2 * END);
  size_t n = 0;
  long size = -1;
  if (f && b) {
    n = fread(b, 1, END, f);
    if (fseek(f, 0, SEEK_END) == 0) size = ftell(f);
    if (size > END && fseek(f, size > 2 * END ? size - END : END, SEEK_SET) == 0) n += fread(b + n, 1, END, f);
  }
  if (f) fclose(f);
  if (size > 0) {
    h->patch_size = (uint32_t)size;
    h->patch_crc = patch_crc32(b, n);
  }
  free(b);
  return size > 0;
}

/* --- setores ------------------------------------------------------------------- */

static uint32_t edc(const uint8_t *d, size_t n) {
  static uint32_t table[256];
  if (!table[1])
    for (uint32_t i = 0; i < 256; i++) {
      uint32_t c = i;
      for (int k = 0; k < 8; k++) c = c >> 1 ^ (c & 1 ? 0xD8018001u : 0);
      table[i] = c;
    }
  uint32_t c = 0;
  while (n--) c = c >> 8 ^ table[(c ^ *d++) & 0xFF];
  return c;
}

static uint8_t bcd(uint32_t v) { return (uint8_t)(v / 10 << 4 | v % 10); }

/* O endereço no cabeçalho do setor: minuto, segundo e quadro. */
static void set_address(uint8_t *s, uint32_t lba) {
  lba += 150;
  s[12] = bcd(lba / 4500);
  s[13] = bcd(lba / 75 % 60);
  s[14] = bcd(lba % 75);
}

static void set_edc(uint8_t *s) {
  uint32_t v = edc(s + 16, 2332);
  for (int i = 0; i < 4; i++) s[2348 + i] = (uint8_t)(v >> (8 * i));
}

/* --- montagem -------------------------------------------------------------------- */

typedef struct Build {
  FILE *out;
  const uint8_t *source; /* a imagem original, mapeada */
  size_t source_size;
  uint32_t source_sectors;
  uint32_t *map;    /* o que vai para o arquivo */
  uint32_t *origin; /* de que setor o pedaço maior deste veio, + 1 */
  uint16_t *biggest;
  uint32_t cap, sectors, fresh;
  uint32_t last;    /* o último setor da origem que serviu */
  uint8_t part[PSX_SECTOR]; /* setor cortado pelo fim da janela */
  size_t part_n;
  uint8_t *pending; /* setores novos ainda não gravados */
  size_t pending_n;
  PatchProgress progress;
  void *user;
  bool stop;
} Build;

#define PENDING 512

static bool source_read(void *user, uint64_t at, uint8_t *buf, size_t n) {
  const Build *b = (const Build *)user;
  if (at > b->source_size || n > b->source_size - at) return false;
  memcpy(buf, b->source + at, n);
  return true;
}

static bool grow(Build *b, uint32_t sectors) {
  if (sectors <= b->cap) return true;
  uint32_t cap = b->cap ? b->cap : 1u << 16;
  while (cap < sectors) cap *= 2;
  uint32_t *map = (uint32_t *)realloc(b->map, cap * sizeof(*map));
  if (map) b->map = map;
  uint32_t *origin = (uint32_t *)realloc(b->origin, cap * sizeof(*origin));
  if (origin) b->origin = origin;
  uint16_t *biggest = (uint16_t *)realloc(b->biggest, cap * sizeof(*biggest));
  if (biggest) b->biggest = biggest;
  if (!map || !origin || !biggest) return false;
  memset(origin + b->cap, 0, (cap - b->cap) * sizeof(*origin));
  memset(biggest + b->cap, 0, (cap - b->cap) * sizeof(*biggest));
  b->cap = cap;
  return true;
}

static void copied(void *user, uint64_t to, uint64_t from, size_t n) {
  Build *b = (Build *)user;
  if (to % PSX_SECTOR != from % PSX_SECTOR) return;
  uint64_t last = (to + n - 1) / PSX_SECTOR;
  if (last >= SECTORS_MAX || !grow(b, (uint32_t)last + 1)) return;
  while (n) {
    const uint32_t s = (uint32_t)(to / PSX_SECTOR);
    const size_t left = PSX_SECTOR - (size_t)(to % PSX_SECTOR), k = n < left ? n : left;
    if (k > b->biggest[s]) {
      b->biggest[s] = (uint16_t)k;
      b->origin[s] = (uint32_t)(from / PSX_SECTOR) + 1;
    }
    to += k;
    from += k;
    n -= k;
  }
}

static bool flush(Build *b) {
  bool ok = !b->pending_n || fwrite(b->pending, PSX_SECTOR, b->pending_n, b->out) == b->pending_n;
  b->pending_n = 0;
  return ok;
}

static bool from_source(Build *b, uint32_t lba, uint32_t from, const uint8_t *s) {
  uint8_t t[PSX_SECTOR];
  if (from >= b->source_sectors) return false;
  memcpy(t, b->source + (size_t)from * PSX_SECTOR, PSX_SECTOR);
  set_address(t, lba);
  if (memcmp(s, t, PSX_SECTOR - 4) != 0) return false;
  uint32_t kind = FROM_SOURCE;
  if (memcmp(s + PSX_SECTOR - 4, t + PSX_SECTOR - 4, 4) != 0) {
    set_edc(t);
    kind = FROM_SOURCE_EDC;
    if (memcmp(s + PSX_SECTOR - 4, t + PSX_SECTOR - 4, 4) != 0) return false;
  }
  b->map[lba] = from | kind << 30;
  b->last = from;
  return true;
}

static bool add_sector(Build *b, const uint8_t *s) {
  const uint32_t lba = b->sectors;
  if (lba >= SECTORS_MAX || !grow(b, lba + 1)) return false;
  b->sectors++;
  /* O que o patch copiou para cá, ou o seguinte ao do setor anterior: o patch
   * pode ter pego um pedaço igual em outro canto do disco. */
  if (b->origin[lba] && from_source(b, lba, b->origin[lba] - 1, s)) return true;
  if (lba && b->last + 1 != b->origin[lba] - 1 && from_source(b, lba, b->last + 1, s)) return true;
  b->map[lba] = b->fresh++ | (uint32_t)FROM_FILE << 30;
  memcpy(b->pending + b->pending_n * PSX_SECTOR, s, PSX_SECTOR);
  return ++b->pending_n < PENDING || flush(b);
}

static bool window(void *user, uint64_t at, const uint8_t *data, size_t n) {
  Build *b = (Build *)user;
  while (n) {
    if (!b->part_n && n >= PSX_SECTOR) {
      if (!add_sector(b, data)) return false;
      data += PSX_SECTOR;
      n -= PSX_SECTOR;
      continue;
    }
    size_t k = PSX_SECTOR - b->part_n < n ? PSX_SECTOR - b->part_n : n;
    memcpy(b->part + b->part_n, data, k);
    b->part_n += k;
    data += k;
    n -= k;
    if (b->part_n == PSX_SECTOR) {
      b->part_n = 0;
      if (!add_sector(b, b->part)) return false;
    }
  }
  /* O tamanho final não vem escrito no patch; o do original serve de medida. */
  float done = (float)((double)(at + 1) / (double)b->source_size);
  if (b->progress && !b->progress(b->user, done < 1.0f ? done : 1.0f)) b->stop = true;
  return !b->stop;
}

/* Os setores novos vão para o arquivo antes de se saber quantos há no mapa: o
 * mapa fica depois deles. */
PatchStatus psx_delta_build(const char *source, const char *patch_path, const char *out,
                            PatchProgress progress, void *user) {
  Header h = {{0}, 0, 0, 0, 0};
  size_t size = 0;
  uint8_t *patch = fingerprint(patch_path, &h) ? fs_read_all(patch_path, &size, PATCH_MAX) : NULL;
  if (!patch) return PATCH_BAD_FORMAT;
  if (!vcdiff_detect(patch, size)) {
    free(patch);
    return PATCH_BAD_FORMAT;
  }
  Build b = {0};
  b.source = fs_map(source, &b.source_size);
  b.source_sectors = h.source_sectors = (uint32_t)(b.source_size / PSX_SECTOR);
  b.progress = progress;
  b.user = user;
  b.pending = (uint8_t *)malloc((size_t)PENDING * PSX_SECTOR);
  b.out = fs_fopen(out, "wb");
  PatchStatus st = b.source && b.pending && b.out && fwrite(&h, sizeof(h), 1, b.out) == 1 ? PATCH_OK : PATCH_NO_MEMORY;
  if (st == PATCH_OK) {
    const VcdiffIo io = {&b, source_read, copied, window};
    st = vcdiff_apply(patch, size, &io);
    if (b.stop) st = PATCH_CANCELLED;
  }
  if (st == PATCH_OK && b.part_n) st = PATCH_BAD_FORMAT; /* não é uma imagem de disco */
  if (st == PATCH_OK) {
    memcpy(h.magic, k_magic, sizeof(h.magic));
    h.sectors = b.sectors;
    if (!flush(&b) || fwrite(b.map, sizeof(*b.map), b.sectors, b.out) != b.sectors || seek64(b.out, 0) != 0 ||
        fwrite(&h, sizeof(h), 1, b.out) != 1)
      st = PATCH_NO_MEMORY;
  }
  if (b.out && fclose(b.out) != 0 && st == PATCH_OK) st = PATCH_NO_MEMORY;
  if (st != PATCH_OK) fs_remove_tree(out);
  fs_unmap(b.source, b.source_size);
  free(b.pending);
  free(b.map);
  free(b.origin);
  free(b.biggest);
  free(patch);
  return st;
}

/* --- leitura ------------------------------------------------------------------------- */

PsxDelta *psx_delta_open(const char *path, uint32_t source_sectors, const char *patch_path) {
  Header h, want = {{0}, 0, 0, 0, 0};
  FILE *f = fs_fopen(path, "rb");
  if (!f) return NULL;
  PsxDelta *d = NULL;
  if (fread(&h, sizeof(h), 1, f) == 1 && memcmp(h.magic, k_magic, sizeof(h.magic)) == 0 &&
      h.source_sectors == source_sectors && h.sectors && h.sectors <= SECTORS_MAX && fingerprint(patch_path, &want) &&
      want.patch_size == h.patch_size && want.patch_crc == h.patch_crc)
    d = (PsxDelta *)calloc(1, sizeof(*d));
  if (d) {
    d->f = f;
    d->sectors = h.sectors;
    d->map = (uint32_t *)malloc(h.sectors * sizeof(*d->map));
    const long tail = -(long)(h.sectors * sizeof(*d->map));
    bool ok = d->map && fseek(f, tail, SEEK_END) == 0 && fread(d->map, sizeof(*d->map), h.sectors, f) == h.sectors;
    if (ok) return d;
    psx_delta_close(d);
    return NULL;
  }
  fclose(f);
  return NULL;
}

void psx_delta_close(PsxDelta *d) {
  if (!d) return;
  fclose(d->f);
  free(d->map);
  free(d);
}

uint32_t psx_delta_sectors(const PsxDelta *d) { return d->sectors; }

uint32_t psx_delta_read(PsxDelta *d, FILE *source, uint32_t lba, uint32_t n, uint8_t *out) {
  if (lba >= d->sectors) return 0;
  if (n > d->sectors - lba) n = d->sectors - lba;
  uint32_t got = 0;
  while (got < n) {
    /* Quantos seguidos vêm em ordem do mesmo lugar. */
    const uint32_t *v = d->map + lba + got;
    const bool fresh = KIND(*v) == FROM_FILE;
    uint32_t run = 1;
    while (run < n - got && (KIND(v[run]) == FROM_FILE) == fresh && INDEX(v[run]) == INDEX(*v) + run) run++;
    FILE *f = fresh ? d->f : source;
    uint8_t *to = out + (size_t)got * PSX_SECTOR;
    if (seek64(f, (int64_t)INDEX(*v) * PSX_SECTOR + (fresh ? (int64_t)sizeof(Header) : 0)) != 0) break;
    const uint32_t k = (uint32_t)fread(to, PSX_SECTOR, run, f);
    for (uint32_t i = 0; i < k && !fresh; i++) {
      set_address(to + (size_t)i * PSX_SECTOR, lba + got + i);
      if (KIND(v[i]) == FROM_SOURCE_EDC) set_edc(to + (size_t)i * PSX_SECTOR);
    }
    got += k;
    if (k < run) break;
  }
  return got;
}

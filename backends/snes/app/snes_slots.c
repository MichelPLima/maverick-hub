/* Lugares de save state: ver snes_slots.h. */
#include "snes_slots.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "snes_frame.h"
#include "snes_rewind.h"
#include "ui/i18n.h"
#include "util/fs.h"
#include "video/video.h"

#define THUMB_W 128
#define THUMB_H 112
#define HEAD_BYTES (4 + 8 + 48 + 4)

static char s_dir[1100], s_id[32];

void snes_slots_init(const char *dir, const char *id) {
  snprintf(s_dir, sizeof(s_dir), "%s", dir);
  snprintf(s_id, sizeof(s_id), "%s", id);
}

static bool slot_path(char *out, size_t n, int slot, const char *ext) {
  if (!s_dir[0] || slot < 0 || slot >= SLOTS_COUNT) return false;
  if (slot == 0) snprintf(out, n, "%s%s-estado.%s", s_dir, s_id, ext);
  else snprintf(out, n, "%s%s-estado-%d.%s", s_dir, s_id, slot + 1, ext);
  return true;
}

bool snes_slots_used(int slot) {
  char path[1200];
  return slot_path(path, sizeof(path), slot, "sav") && fs_exists(path);
}

/* O meio da imagem (256 x 224, sem as margens do widescreen) pela metade. */
static bool make_thumb(uint8_t *out) {
  int w = 0, h = 0;
  const uint32_t *img = snes_frame_image(&w, &h);
  if (!img || w < THUMB_W * 2 || h < THUMB_H * 2) return false;
  int x0 = (w - THUMB_W * 2) / 2, y0 = (h - THUMB_H * 2) / 2;
  for (int y = 0; y < THUMB_H; y++)
    for (int x = 0; x < THUMB_W; x++) {
      const uint8_t *a = (const uint8_t *)&img[(y0 + y * 2) * w + x0 + x * 2];
      const uint8_t *b = a + (size_t)w * 4;
      uint8_t *o = out + ((size_t)y * THUMB_W + (size_t)x) * 4;
      for (int k = 0; k < 3; k++) o[k] = (uint8_t)((a[k] + a[k + 4] + b[k] + b[k + 4] + 2) / 4);
      o[3] = 255;
    }
  return true;
}

bool snes_slots_save(int slot, bool msu_stale, const char *place) {
  char path[1200];
  if (!slot_path(path, sizeof(path), slot, "sav")) return false;
  int size = 0;
  uint8_t *state = snes_memstate_save(&size);
  /* Grava ao lado e troca no fim: um arquivo pela metade não apaga o antigo. */
  char tmp[1210];
  snprintf(tmp, sizeof(tmp), "%s.tmp", path);
  bool ok = state && fs_write_all(tmp, state, (size_t)size);
  free(state);
  if (!ok || !fs_rename(tmp, path)) return false;
  uint8_t stale = msu_stale ? 1 : 0;
  slot_path(path, sizeof(path), slot, "msu");
  fs_write_all(path, &stale, 1);

  static uint8_t img[HEAD_BYTES + THUMB_W * THUMB_H * 4];
  memset(img, 0, HEAD_BYTES);
  memcpy(img, "MHT2", 4);
  int64_t now = (int64_t)time(NULL);
  memcpy(img + 4, &now, 8);
  snprintf((char *)img + 12, 48, "%s", place ? place : "");
  uint16_t dim[2] = {THUMB_W, THUMB_H};
  if (!make_thumb(img + HEAD_BYTES)) dim[0] = dim[1] = 0;
  memcpy(img + 60, dim, 4);
  slot_path(path, sizeof(path), slot, "img");
  fs_write_all(path, img, HEAD_BYTES + (size_t)dim[0] * dim[1] * 4);
  return true;
}

bool snes_slots_load(int slot, bool *msu_stale) {
  char path[1200];
  if (!slot_path(path, sizeof(path), slot, "sav") || !fs_exists(path)) return false;
  size_t size = 0;
  uint8_t *state = fs_read_all(path, &size, 1 << 20);
  bool ok = state && snes_memstate_load(state, (int)size);
  free(state);
  if (!ok) return false;
  slot_path(path, sizeof(path), slot, "msu");
  uint8_t *stale = fs_read_all(path, &size, 16);
  *msu_stale = stale && size >= 1 && stale[0];
  free(stale);
  return true;
}

void snes_slots_view(Slots *s) {
  static int images[SLOTS_COUNT];
  static bool ready;
  if (!ready)
    for (int i = 0; i < SLOTS_COUNT; i++) images[i] = -1;
  ready = true;
  for (int i = 0; i < SLOTS_COUNT; i++) {
    SlotView *v = &s->slot[i];
    memset(v, 0, sizeof(*v));
    v->image = -1;
    v->used = snes_slots_used(i);
    if (!v->used) continue;
    char path[1200];
    slot_path(path, sizeof(path), i, "img");
    size_t size = 0;
    uint8_t *img = fs_read_all(path, &size, 1 << 20);
    if (img && size >= HEAD_BYTES && memcmp(img, "MHT2", 4) == 0) {
      int64_t when;
      uint16_t dim[2];
      memcpy(&when, img + 4, 8);
      memcpy(dim, img + 60, 4);
      memcpy(v->place, img + 12, sizeof(v->place) - 1);
      time_t t = (time_t)when;
      struct tm *tm = localtime(&t);
      if (tm) strftime(v->when, sizeof(v->when), i18n_lang() == LANG_EN ? "%Y-%m-%d %H:%M" : "%d/%m/%Y %H:%M", tm);
      if (dim[0] && dim[1] && size >= HEAD_BYTES + (size_t)dim[0] * dim[1] * 4) {
        const uint32_t *px = (const uint32_t *)(void *)(img + HEAD_BYTES);
        if (images[i] < 0) images[i] = video_image_create(px, dim[0], dim[1]);
        else video_image_update(images[i], px, dim[0], dim[1]);
        v->image = images[i];
      }
    }
    free(img);
  }
}

/* Lugares de save state do SNES: ver snes_slots.h. */
#include "snes_slots.h"

#include <stdlib.h>

#include "app/state_slots.h"
#include "snes_frame.h"
#include "snes_rewind.h"
#include "util/fs.h"

void snes_slots_init(const char *dir, const char *id) { state_slots_init(dir, id); }
bool snes_slots_used(int slot) { return state_slots_used(slot); }
void snes_slots_view(Slots *s) { state_slots_view(s); }

bool snes_slots_save(int slot, bool msu_stale, const char *place) {
  int size = 0, w = 0, h = 0;
  uint8_t *state = snes_memstate_save(&size);
  const uint32_t *img = snes_frame_image(&w, &h);
  bool ok = state && state_slots_write(slot, state, (size_t)size, img, w, h, 256, 224, place);
  free(state);
  if (!ok) return false;
  char path[1200];
  uint8_t stale = msu_stale ? 1 : 0;
  state_slots_path(path, sizeof(path), slot, "msu");
  fs_write_all(path, &stale, 1);
  return true;
}

bool snes_slots_load(int slot, bool *msu_stale) {
  size_t size = 0;
  uint8_t *state = state_slots_read(slot, &size, 1 << 20);
  bool ok = state && snes_memstate_load(state, (int)size);
  free(state);
  if (!ok) return false;
  char path[1200];
  state_slots_path(path, sizeof(path), slot, "msu");
  uint8_t *stale = fs_exists(path) ? fs_read_all(path, &size, 16) : NULL;
  *msu_stale = stale && size >= 1 && stale[0];
  free(stale);
  return true;
}

/* De que objeto é cada entrada do OAM: ver mmx_sprites.h. */
#include "mmx_sprites.h"

#include <string.h>

#include "snes_frame.h"

static MmxSprite s_cur[128], s_prev[128];
static int s_users;
static uint8_t (*s_tagger)(uint16_t, const uint8_t *);

void mmx_sprites_use(int user, bool on) { s_users = on ? s_users | user : s_users & ~user; }

bool mmx_sprites_active(void) { return s_users != 0; }

void mmx_sprites_set_tagger(uint8_t (*tag)(uint16_t, const uint8_t *)) { s_tagger = tag; }

void mmx_sprites_reset(void) {
  memset(s_cur, 0, sizeof(s_cur));
  memset(s_prev, 0, sizeof(s_prev));
}

uint8_t mmx_sprites_tag(uint16_t obj) { return s_tagger ? s_tagger(obj, snes_frame_wram()) : 0; }

void mmx_sprites_drawn(int first, int end, const uint8_t *oam, uint16_t obj, int x, int y, uint8_t type,
                       uint8_t tag) {
  for (int i = first; i < end && i < 128; i++) {
    const uint8_t *e = oam + i * 4;
    s_prev[i] = s_cur[i];
    s_cur[i].obj = obj;
    s_cur[i].sig = (uint32_t)e[0] | (uint32_t)e[1] << 8 | (uint32_t)e[2] << 16 | (uint32_t)e[3] << 24;
    s_cur[i].x = (int16_t)x;
    s_cur[i].y = (int16_t)y;
    s_cur[i].type = type;
    s_cur[i].tag = tag;
  }
}

const MmxSprite *mmx_sprites_find(int i, uint32_t sig) {
  if (s_cur[i].obj && s_cur[i].sig == sig) return &s_cur[i];
  if (s_prev[i].obj && s_prev[i].sig == sig) return &s_prev[i];
  return NULL;
}

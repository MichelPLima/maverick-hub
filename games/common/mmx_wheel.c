/* Roda de armas: ver mmx_wheel.h. */
#include "mmx_wheel.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mmx_items.h"
#include "snes_frame.h"
#include "snes_hooks.h"
#include "ui/i18n.h"
#include "ui/wheel.h"
#include "video/video.h"

#define MAX_WEAPONS 10
#define MAX_SLOTS (MAX_WEAPONS + 2)
#define SLOT_NONE (-1)
#define OWNED 0x40
#define ENERGY 0x3F
#define ENERGY_FULL 28
#define TANK_ENERGY 0x0F
#define TANK_FULL 14
#define TANK_COUNT 4
#define PENDING_FRAMES 60 /* quanto um pedido espera o jogo deixar trocar */
#define HEAL_FRAMES 2     /* quadros por unidade de vida, como na pausa do X2 */

static const MmxWheelGame *G;
static struct {
  bool enabled;
  int pending, pending_left; /* arma pedida (-1 = nenhuma) e quadros que ela ainda espera */
  bool leaving;              /* passou por leave: falta escolher */
  Wheel wheel;
  int heal_tank, heal_timer; /* tanque em uso (-1 = nenhum) */
  bool heal_double, heal_half;
} S = {.pending = SLOT_NONE, .wheel = {.aim = SLOT_NONE}, .heal_tank = -1};

/* --- vagas da roda --------------------------------------------------------- */

/* O buster no alto, as armas 1 a 4 descendo pela direita, o sub-tanque
 * embaixo e as armas 5 a 8 subindo pela esquerda; as extras (Giga Crush,
 * radar, Hyper Charge) ficam ao lado do sub-tanque. */
static int side_count(void) { return G->count > 8 ? 5 : 4; }
static int slot_count(void) { return 2 + 2 * side_count(); }

/* Arma da vaga: 0 = buster, 1 em diante, MMX_WHEEL_TANK ou -1 (vazia). */
static int slot_weapon(int slot) {
  int side = side_count();
  if (slot == 0) return 0;
  if (slot == side + 1) return MMX_WHEEL_TANK;
  if (slot <= 4) return slot;
  if (slot == 5) return 9; /* só com side = 5 */
  int left = slot - side - 2; /* 0 = ao lado do sub-tanque */
  if (side == 5) {
    if (left == 0) return G->count >= 10 ? 10 : -1;
    left--;
  }
  return 5 + left;
}

static int best_tank(const uint8_t *ram) {
  int best = -1, energy = 0;
  for (int i = 0; i < TANK_COUNT; i++) {
    uint8_t t = ram[G->tanks + i];
    if ((t & 0x80) && (t & TANK_ENERGY) > energy) {
      best = i;
      energy = t & TANK_ENERGY;
    }
  }
  return best;
}

static bool has_tank(const uint8_t *ram) {
  for (int i = 0; i < TANK_COUNT; i++)
    if (ram[G->tanks + i] & 0x80) return true;
  return false;
}

static bool owned(const uint8_t *ram, int weapon) {
  if (weapon == 0) return true;
  if (weapon == MMX_WHEEL_TANK) return has_tank(ram);
  if (weapon < 1 || weapon > G->count) return false;
  return (ram[G->weapons + 2 * weapon] & OWNED) != 0;
}

/* O X pode trocar agora (a roda pode abrir)? */
static bool ready(const uint8_t *ram) {
  return ram && G->playing(ram) && (ram[G->hp] & 0x7F) && !(G->blocked && ram[G->blocked]);
}

/* --- troca pelo código do jogo ---------------------------------------------- */

static bool choose(SnesHookCpu *c) {
  uint8_t *ram = snes_frame_wram();
  int weapon = S.pending;
  S.pending = SLOT_NONE;
  S.leaving = false;
  ram[G->weapon] = (uint8_t)(weapon * 2);
  snes_hook_jump(c, weapon ? G->select_weapon : G->select_buster);
  return true;
}

static bool on_buttons(SnesHookCpu *c, void *user) {
  (void)user;
  if (S.pending < 0) return false;
  const uint8_t *ram = snes_frame_wram();
  if (ram[G->weapon] == S.pending * 2) {
    S.pending = SLOT_NONE;
    return false;
  }
  if (!G->leave) return choose(c);
  S.leaving = true;
  snes_hook_jump(c, G->leave);
  return true;
}

static bool on_leave_done(SnesHookCpu *c, void *user) {
  (void)user;
  return S.leaving && S.pending >= 0 ? choose(c) : false;
}

/* --- sub-tanque -------------------------------------------------------------- */

static void play_sound(uint8_t *ram, uint8_t sound) {
  int wr = ram[G->sound_queue_wr] & 0x1E;
  ram[G->sound_queue + wr] = sound;
  ram[G->sound_queue + wr + 1] = 0;
  ram[G->sound_queue_wr] = (uint8_t)((wr + 2) & 0x1E);
}

static void tank_start(uint8_t *ram) {
  int hp = ram[G->hp] & 0x7F, tank = best_tank(ram);
  if (S.heal_tank >= 0 || tank < 0 || !hp || hp >= ram[G->max_hp]) return;
  S.heal_tank = tank;
  S.heal_timer = 1;
  /* Cheio, cada unidade do tanque vale duas de vida. */
  S.heal_double = (ram[G->tanks + tank] & TANK_ENERGY) >= TANK_FULL;
  S.heal_half = false;
}

static void tank_step(uint8_t *ram) {
  if (S.heal_tank < 0) return;
  uint8_t *tank = &ram[G->tanks + S.heal_tank], *hp = &ram[G->hp];
  if (!(*tank & 0x80) || !(*tank & TANK_ENERGY) || !(*hp & 0x7F)) {
    S.heal_tank = -1;
    return;
  }
  if (!G->playing(ram) || --S.heal_timer > 0) return;
  S.heal_timer = HEAL_FRAMES;
  if ((*hp & 0x7F) >= ram[G->max_hp]) { /* como na pausa: o que sobra se perde */
    *tank = 0x80;
    S.heal_tank = -1;
    return;
  }
  *hp = (uint8_t)(((*hp & 0x7F) + 1) | 0x80); /* bit 7: a barra precisa ser redesenhada */
  play_sound(ram, G->tank_sound);
  S.heal_half = !S.heal_half;
  if (!S.heal_double || !S.heal_half) (*tank)--;
}

static int s_images[MAX_SLOTS]; /* uma por vaga; 0 = ainda não criada (guarda + 1) */

/* --- pedidos ------------------------------------------------------------------ */

void mmx_wheel_force(int slot) {
  uint8_t *ram = snes_frame_wram();
  if (!G || !ready(ram) || !owned(ram, slot)) return;
  if (slot == MMX_WHEEL_TANK) {
    tank_start(ram);
    return;
  }
  S.pending = slot;
  S.pending_left = PENDING_FRAMES;
}

void mmx_wheel_select(int slot) {
  if (S.enabled) mmx_wheel_force(slot);
}

/* As vagas, como estão agora. */
static int fill_slots(const uint8_t *ram, WheelSlot out[WHEEL_MAX_SLOTS]) {
  int n = slot_count(), cur = ram[G->weapon] / 2, tank = best_tank(ram);
  bool heal = tank >= 0 && (ram[G->hp] & 0x7F) < ram[G->max_hp];
  memset(out, 0, sizeof(out[0]) * WHEEL_MAX_SLOTS);
  for (int i = 0; i < n; i++) {
    WheelSlot *v = &out[i];
    int w = slot_weapon(i);
    v->image = s_images[i] - 1;
    if (w < 0) continue;
    v->used = true;
    v->owned = owned(ram, w);
    v->current = w == cur;
    if (w == MMX_WHEEL_TANK) {
      v->energy = tank < 0 ? 0 : (float)(ram[G->tanks + tank] & TANK_ENERGY) / TANK_FULL;
      v->dim = !heal;
      v->name = tr("Sub-tanque");
    } else {
      int energy = w ? ram[G->weapons + 2 * w] & ENERGY : 0;
      v->energy = w ? (float)energy / ENERGY_FULL : -1;
      v->dim = w && !energy;
      v->name = w ? G->names[w - 1] : "X-Buster";
    }
  }
  return n;
}

void mmx_wheel_update(float x, float y) {
  uint8_t *ram = snes_frame_wram();
  if (!G || !ram) return;
  tank_step(ram);
  if (S.pending >= 0 && --S.pending_left <= 0) S.pending = SLOT_NONE;
  WheelSlot slots[WHEEL_MAX_SLOTS];
  int n = fill_slots(ram, slots);
  int chosen = wheel_update(&S.wheel, slots, n, S.enabled && ready(ram), x, y);
  if (chosen >= 0) mmx_wheel_force(slot_weapon(chosen));
}

/* --- desenho -------------------------------------------------------------------- */

#define ICON WHEEL_ICON
#define OBJ_VRAM 0x6000 /* base dos tiles dos sprites (palavras), igual nos três */
#define BUSTER_TILE 0x86 /* o X no pé da barra de vida */
#define BUSTER_PAL 0xA0

static bool s_stale = true;     /* trocou de jogo: refazer */

static uint32_t rgb15(unsigned v) {
  unsigned r = v & 31, g = v >> 5 & 31, b = v >> 10 & 31;
  return ((r << 3) | (r >> 2)) | (((g << 3) | (g >> 2)) << 8) | (((b << 3) | (b >> 2)) << 16) | 0xFF000000u;
}

static const uint8_t *rom_at(unsigned bank, unsigned addr, uint32_t need) {
  uint32_t size, off = (uint32_t)(bank & 0x7F) * 0x8000u + (addr & 0x7FFF);
  const uint8_t *rom = snes_frame_rom(&size);
  return rom && off + need <= size ? rom + off : NULL;
}

static unsigned word(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }

/* Um tile de 8 x 8, 4 bits por pixel, na posição (x0, y0) de um quadro de 16 x 16. */
static void put_tile(uint32_t *px, int x0, int y0, const uint8_t *t, const uint32_t pal[16]) {
  for (int y = 0; y < 8; y++)
    for (int x = 0; x < 8; x++) {
      int s = 7 - x;
      int c = (t[2 * y] >> s & 1) | (t[2 * y + 1] >> s & 1) << 1 | (t[16 + 2 * y] >> s & 1) << 2 |
              (t[17 + 2 * y] >> s & 1) << 3;
      px[(y0 + y) * ICON + x0 + x] = c ? pal[c] : 0;
    }
}

/* Ícone da arma como a barra de energia mostra, montado da ROM. */
static bool weapon_icon(int weapon, uint32_t px[ICON * ICON]) {
  const uint8_t *half[2] = {NULL, NULL};
  const uint8_t *p = rom_at(6, G->gfx_table + 0x3Eu + 2u * (unsigned)weapon, 2);
  p = p ? rom_at(6, word(p), 7 * 16) : NULL;
  /* Lista: tamanho, endereço na VRAM, origem e banco; acaba num tamanho ímpar. */
  for (int i = 0; p && i < 16 && !(p[0] & 1); i++, p += 7) {
    if (word(p) < 0x40) continue;
    if (word(p + 2) == G->icon_top) half[0] = rom_at(p[6], word(p + 4), 0x40);
    if (word(p + 2) == G->icon_bottom) half[1] = rom_at(p[6], word(p + 4), 0x40);
  }
  if (!half[0] || !half[1]) return false;
  uint32_t pal[16] = {0};
  p = rom_at(6, G->pal_table + 0x40u + 2u * (unsigned)weapon, 2);
  p = p ? rom_at(6, word(p), 4) : NULL;
  if (!p || p[0] != 16) return false;
  const uint8_t *colors = rom_at(G->pal_bank, word(p + 1), 32);
  if (!colors) return false;
  for (int i = 0; i < 16; i++) pal[i] = rgb15(word(colors + 2 * i));
  for (int h = 0; h < 2; h++)
    for (int k = 0; k < 2; k++) put_tile(px, 8 * k, 8 * h, half[h] + 32 * k, pal);
  return true;
}

/* O emblema do buster está sempre na VRAM durante a fase. */
static bool buster_icon(uint32_t px[ICON * ICON]) {
  const uint8_t *vram = snes_frame_vram();
  const uint16_t *cg = snes_frame_cgram();
  if (!vram || !cg) return false;
  uint32_t pal[16];
  for (int i = 0; i < 16; i++) pal[i] = rgb15(cg[BUSTER_PAL + i]);
  for (int h = 0; h < 2; h++)
    for (int k = 0; k < 2; k++)
      put_tile(px, 8 * k, 8 * h, vram + 2 * (OBJ_VRAM + 0x10 * (BUSTER_TILE + 0x10 * h + k)), pal);
  return true;
}

/* Vaga pronta: a moldura e, dentro, o miolo do ícone do jogo (10 x 11 pixels). */
static void make_slot(int weapon, uint32_t out[ICON * ICON]) {
  if (weapon == MMX_WHEEL_TANK) {
    uint32_t g[MMX_ITEM_GLYPH_W * MMX_ITEM_GLYPH_H];
    mmx_items_glyph(MMX_ITEM_TANK, g);
    wheel_tank_icon(out, g, MMX_ITEM_GLYPH_W, MMX_ITEM_GLYPH_H);
    return;
  }
  wheel_frame(out);
  uint32_t icon[ICON * ICON] = {0};
  if (!(weapon ? weapon_icon(weapon, icon) : buster_icon(icon))) return;
  for (int y = 1; y <= 11; y++)
    for (int x = 3; x <= 12; x++)
      if (icon[y * ICON + x]) out[(y + 1) * ICON + x] = icon[y * ICON + x];
}

static void refresh_images(void) {
  static uint32_t buster_seen;
  uint32_t px[ICON * ICON];
  for (int i = 0; i < slot_count(); i++) {
    int w = slot_weapon(i);
    if (w < 0 || (!s_stale && s_images[i] && w != 0)) continue;
    make_slot(w, px);
    if (w == 0) { /* o emblema vem da VRAM: só manda de novo se mudou */
      uint32_t h = 2166136261u;
      for (int k = 0; k < ICON * ICON; k++) h = (h ^ px[k]) * 16777619u;
      if (s_images[i] && !s_stale && h == buster_seen) continue;
      buster_seen = h;
    }
    if (!s_images[i]) s_images[i] = video_image_create(px, ICON, ICON) + 1;
    else video_image_update(s_images[i] - 1, px, ICON, ICON);
  }
  s_stale = false;
}

void mmx_wheel_draw(int fw, int fh) {
  (void)fw;
  (void)fh;
  const uint8_t *ram = snes_frame_wram();
  int iw, ih;
  if (!G || !ram || S.wheel.show <= 0.0f || !video_game_pixels(&iw, &ih)) return;
  refresh_images();
  WheelSlot slots[WHEEL_MAX_SLOTS];
  int n = fill_slots(ram, slots);
  float px = (float)(int16_t)(word(ram + G->player + 5) - word(ram + G->cam_x)) + (float)(iw - 256) * 0.5f;
  float py = (float)(int16_t)(word(ram + G->player + 8) - word(ram + G->cam_y));
  wheel_draw(&S.wheel, slots, n, px, py);
}

/* --- começo ------------------------------------------------------------------------ */

void mmx_wheel_reset(void) {
  S.pending = SLOT_NONE;
  S.leaving = false;
  wheel_reset(&S.wheel);
  S.heal_tank = -1;
}

void mmx_wheel_set_enabled(bool on) {
  S.enabled = on;
  if (!on) mmx_wheel_reset();
}

bool mmx_wheel_enabled(void) { return S.enabled; }

void mmx_wheel_init(const MmxWheelGame *game) {
  if (G != game) s_stale = true;
  G = game;
  mmx_wheel_reset();
  snes_hooks_add(game->hook, on_buttons, NULL);
  if (game->leave) snes_hooks_add(game->leave_done, on_leave_done, NULL);
}

#define WEAPON_OWNED 0x40
#define WEAPON_FULL 0x1C
#define HP_REDRAW 0x80 /* refaz a barra */

void mmx_wheel_refill(int count) {
  uint8_t *ram = snes_frame_wram();
  if (!G || !ram) return;
  for (int k = 1; k <= count && k <= G->count; k++) ram[G->weapons + 2 * k] = WEAPON_OWNED | WEAPON_FULL;
  ram[G->hp] = (uint8_t)(ram[G->max_hp] | HP_REDRAW);
}

bool mmx_wheel_hold(int slot) {
  const uint8_t *ram = snes_frame_wram();
  if (!G || !ram || ram[G->weapon] == slot * 2) return true;
  if (S.pending < 0) mmx_wheel_force(slot);
  return false;
}

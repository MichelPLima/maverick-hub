/*
 * Mega Man X3: o módulo do jogo para o programa do hub
 * (backends/snes/app/snes_game.h). O chip Cx4 do cartucho fica em
 * backends/snes/cx4.
 */
#include "mmx3_game.h"

#include <stdio.h>
#include <string.h>

#include "cx4/cx4.h"
#include "mmx3_glow.h"
#include "mmx3_items.h"
#include "mmx3_wide.h"
#include "mmx_cx4_compare.h"
#include "mmx_cx4_sprites.h"
#include "mmx_diff.h"
#include "mmx_margin.h"
#include "mmx_motion.h"
#include "mmx_msu.h"
#include "mmx_save.h"
#include "mmx_wide.h"
#include "ui/i18n.h"

/* Texto do games/mmx3/config/rom.toml, embutido pelo CMake (k_mmx3_rom_toml). */
#include "mmx3_rom_toml.h"

#ifdef MMX3_HAS_GEN
SNES_GEN_DECLARE(mmx3, k_gen);
#endif

/* --- MSU-1 ------------------------------------------------------------------ */

/* As músicas são blocos da tabela em $09:8000. Numeração em
 * docs/context/mmx3-motor.md. */
static const MmxMsuGame k_msu = {
    .id = "mmx3",
    .play_scene = 0x0084D7,
    .hook_new_song = 0x0084EC,
    .hook_restart = 0x0084F8,
    .upload_song = 0x0084E8,
    .enqueue_stop = 0x008567,
    .ram_queue = 0x09A2,
    .ram_queue_wr = 0x09D3,
    .first_song = 0x12,
    .last_song = 0x31,
    .track_base = 0x11,
};

static void msu_init(const Options *o, const char *default_dir) { mmx_msu_init(&k_msu, o, default_dir); }

/* --- dificuldade ------------------------------------------------------------- */

static const MmxDiffGame k_diff = {
    .hook_x_damage = {0x04CDFB, 0x04D08F}, /* LDA $09FF */
    .hook_enemy_damage = 0x04CF3D,         /* SBC $E4A5,y */
    .damage_table = 0xE4A5,
    .enemies = 0x0D18,
    .enemy_count = 15,
};

/* --- salvamento automático ---------------------------------------------------- */

#define RAM_STAGE 0x1FAE
#define RAM_DOPPLER_STAGE 0x1FAF /* fase do laboratório do Doppler em que está (0 a 3; 5 depois do fim) */
#define DOPPLER_LAST 3
#define RAM_SCENES 0x1FB0     /* cenas entre fases já vistas: $40 com dois chefes, $E0 com os oito */
#define RAM_ZERO 0x1FB2       /* $40 = o Zero saiu do jogo, $80 = o X tem o sabre dele */
#define RAM_LIVES 0x1FB4
#define RAM_TANKS 0x1FB7      /* 4 sub-tanques: $80 = tem, mais a energia */
#define RAM_WEAPONS 0x1FBC    /* 8 armas, 2 bytes cada: bit 6 = tem (chefe vencido) */
#define RAM_HYPER_CHARGE 0x1FCC /* $40 com o chip dos braços */
#define RAM_BUSTER 0x1FD0
#define RAM_UPGRADES 0x1FD1   /* bits 0-3 armadura, 4-7 sub-tanques */
#define RAM_MAX_HP 0x1FD2
#define RAM_INTRO 0x1FD3      /* $40 = fase de introdução concluída */
#define RAM_HEARTS 0x1FD4
#define RAM_PARTS 0x1FD7      /* bits 0-3 Ride Armors, 4-7 chips */
#define RAM_RIVALS 0x1FD8     /* Bit, Byte e Vile: bits 0-5 */
#define CHIP_ARMS 0x20
#define WEAPON_OWNED 0x40

enum { SAVE_UPGRADES, SAVE_HEARTS, SAVE_BOSSES, SAVE_INTRO, SAVE_PARTS, SAVE_RIVALS, SAVE_ZERO, SAVE_DOPPLER, SAVE_FIELDS };

static void save_read(const uint8_t *r, uint8_t *v) {
  v[SAVE_UPGRADES] = r[RAM_UPGRADES];
  v[SAVE_HEARTS] = r[RAM_HEARTS];
  for (int i = 0; i < 8; i++)
    if (r[RAM_WEAPONS + 2 * i] & WEAPON_OWNED) v[SAVE_BOSSES] |= (uint8_t)(1u << i);
  v[SAVE_INTRO] = r[RAM_INTRO] ? 0x40 : 0;
  v[SAVE_PARTS] = r[RAM_PARTS];
  v[SAVE_RIVALS] = r[RAM_RIVALS] & 0x3F;
  v[SAVE_ZERO] = r[RAM_ZERO] & 0xC0;
  v[SAVE_DOPPLER] = r[RAM_DOPPLER_STAGE] > DOPPLER_LAST ? DOPPLER_LAST : r[RAM_DOPPLER_STAGE];
}

/* O que o decodificador da senha escreve ($00:F1DE-$F2CA). A senha não guarda a
 * fase do laboratório (volta sempre para a primeira); aqui ela volta para a que
 * faltava. */
static void save_write(uint8_t *r, const uint8_t *v) {
  int bosses = mmx_save_bits(v[SAVE_BOSSES]);
  r[RAM_ZERO] = v[SAVE_ZERO];
  r[RAM_UPGRADES] = v[SAVE_UPGRADES];
  memset(r + RAM_TANKS, 0, 4);
  int t = 0;
  for (int bit = 7; bit >= 4; bit--)
    if (v[SAVE_UPGRADES] & (1u << bit)) r[RAM_TANKS + t++] = 0x80; /* sub-tanque vazio */
  r[RAM_HEARTS] = v[SAVE_HEARTS];
  r[RAM_MAX_HP] = (uint8_t)(0x10 + 2 * mmx_save_bits(v[SAVE_HEARTS]));
  for (int i = 0; i < 8; i++) r[RAM_WEAPONS + 2 * i] = (v[SAVE_BOSSES] >> i) & 1 ? WEAPON_OWNED : 0;
  r[RAM_SCENES] = bosses == 8 ? 0xE0 : bosses >= 2 ? 0x60 : 0;
  r[RAM_PARTS] = v[SAVE_PARTS];
  r[RAM_HYPER_CHARGE] = v[SAVE_PARTS] & CHIP_ARMS ? WEAPON_OWNED : 0;
  r[RAM_RIVALS] = v[SAVE_RIVALS];
  r[RAM_BUSTER] = 0x40;
  r[RAM_INTRO] = v[SAVE_INTRO] ? 0x40 : 0;
  r[RAM_DOPPLER_STAGE] = v[SAVE_DOPPLER] > DOPPLER_LAST ? DOPPLER_LAST : v[SAVE_DOPPLER];
  r[RAM_LIVES] = 2;
  r[RAM_STAGE] = 0;
}

static const MmxSaveGame k_save = {
    .id = "mmx3",
    .field_count = SAVE_FIELDS,
    .fields = {"upgrades", "hearts", "bosses", "intro", "parts", "rivals", "zero", "doppler"},
    .keeps = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 0},
    .read = save_read,
    .write = save_write,
    .ram_mode = 0x00D0,
    .hook_wait = 0x00816E,
    .hook_logo = 0x008347,  /* JSR $83BD: botão apertado na abertura? */
    .logo_exit = 0x0083A2,
    .hook_title = 0x0083B6, /* JMP $885C */
    .password_accepted = 0x008FFE,
    .hook_password_screen = 0x009014, /* JSR $ED42 */
    .after_password_screen = 0x00901D,
};

static void save_init(const char *path) { mmx_save_init(&k_save, path); }

static bool save_summary(char *text, size_t n) {
  uint8_t v[MMX_SAVE_MAX_FIELDS];
  if (!mmx_save_peek(v)) return false;
  snprintf(text, n, tr("%d de 8 chefes, %d corações, %d sub-tanques, %d peças da armadura."),
           mmx_save_bits(v[SAVE_BOSSES]), mmx_save_bits(v[SAVE_HEARTS]), mmx_save_bits(v[SAVE_UPGRADES] >> 4),
           mmx_save_bits(v[SAVE_UPGRADES] & 0x0F));
  return true;
}

/* --- menu -------------------------------------------------------------------- */

static const char *const k_off_on[] = {"off", "on", NULL};
static const char *const k_no_yes[] = {"Não", "Sim", NULL};

static const MenuItem k_menu[] = {
    {MENU_ITEM_HEADER, "Jogo", NULL, NULL, NULL, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Dificuldade", "mmx3.difficulty", mmx_diff_values, mmx_diff_labels, MMX_DIFF_DEFAULT, 0, NULL},
    {MENU_ITEM_HEADER, "Melhorias", NULL, NULL, NULL, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Widescreen", "mmx3.widescreen", k_off_on, k_no_yes, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Itens da fase", "mmx3.widescreen.items", k_off_on, k_no_yes, 1, 0, NULL,
     "Com widescreen: na margem, o que falta pegar na fase."},
    {MENU_ITEM_CHOICE, "120 fps", "video.interpolation", k_off_on, k_no_yes, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Sprites sem limite", "video.sprite_unlimited", k_off_on, k_no_yes, 0, 0, NULL,
     "Mostra todos os sprites de cada linha: nada some nas cenas cheias."},
    {MENU_ITEM_CHOICE, "Salvamento automático", "mmx3.autosave", k_off_on, k_no_yes, 0, 0, NULL,
     "Grava o progresso ao pegar um item e ao vencer um chefe."},
    {MENU_ITEM_HEADER, "Aprimoramentos visuais", NULL, NULL, NULL, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Brilho dos tiros", "mmx3.visual.glow", mmx_glow_values, mmx_glow_labels, 0, 0, NULL,
     "Os tiros do X brilham com a própria cor e deixam rastro."},
    {MENU_ITEM_CHOICE, "Brilho dos inimigos", "mmx3.visual.glow_world", k_off_on, k_no_yes, 0, 0, NULL,
     "Tiros dos inimigos, explosões e itens também brilham."},
    {MENU_ITEM_CHOICE, "Aura da carga", "mmx3.visual.charge_aura", k_off_on, k_no_yes, 0, 0, NULL,
     "Enquanto o tiro carrega, o X brilha em volta na cor da carga."},
    {MENU_ITEM_CHOICE, "Rastro do dash", "mmx3.visual.dash_trail", k_off_on, k_no_yes, 0, 0, NULL,
     "No dash, imagens do X ficam para trás."},
    {MENU_ITEM_CHOICE, "Luz no cenário", "mmx3.visual.scene_light", k_off_on, k_no_yes, 0, 0, NULL,
     "Tiros, carga e explosões iluminam o cenário em volta."},
    {MENU_ITEM_CHOICE, "Cenário que brilha", "mmx3.visual.glow_scenery", k_off_on, k_no_yes, 0, 0, NULL,
     "Lava, fios e luzes do cenário brilham em algumas fases."},
    {MENU_ITEM_CHOICE, "Profundidade", "mmx3.visual.depth", k_off_on, k_no_yes, 0, 0, NULL,
     "O fundo distante fica suave e enevoado, como se estivesse longe."},
    {MENU_ITEM_CHOICE, "Sombra do X", "mmx3.visual.x_shadow", k_off_on, k_no_yes, 0, 0, NULL,
     "Tiros e explosões perto do X projetam a sombra dele no cenário."},
};

/* --- opções ------------------------------------------------------------------- */

static void init(const Options *o) {
  cx4_hooks_clear();
  mmx3_wide_reset();
  mmx3_wide_init();
  mmx_diff_init(&k_diff);
  mmx_diff_set(options_get(o, "mmx3.difficulty", "normal"));
  mmx_glow_reset();
  mmx_glow_init(&g_mmx3_glow);
  mmx_glow_load_options(o, "mmx3");
  mmx_cx4_sprites_init(MMX3_LIST_OBJECT);
  mmx_motion_init(mmx_cx4_playing);
  mmx_items_init(mmx3_items_missing);
  mmx_items_set_enabled(options_get_bool(o, "mmx3.widescreen.items", true));
  mmx_margin_set_bars(options_get_bool(o, "mmx3.widescreen.bars", true));
  mmx_margin_set_hud_edge(strcmp(options_get(o, "mmx3.widescreen.hud", "edge"), "center") != 0);
}

static void leave(void) {
  mmx_glow_off();
  mmx_items_leave();
  mmx_motion_set(false);
  mmx3_wide_leave();
  cx4_hooks_clear();
}

static void apply_option(const Options *o, const char *key) {
  if (strcmp(key, "mmx3.difficulty") == 0) mmx_diff_set(options_get(o, key, "normal"));
  if (strcmp(key, "mmx3.widescreen.items") == 0) mmx_items_set_enabled(options_get_bool(o, key, true));
  mmx_glow_apply_option(o, key);
}

static void after_load(void) {
  mmx_cx4_sprites_reset();
  mmx_motion_reset();
  mmx3_wide_after_load();
}

const SnesGame g_mmx3_game = {
    .id = "mmx3",
    .title = "Mega Man X3",
    .rom_toml = k_mmx3_rom_toml,
#ifdef MMX3_HAS_GEN
    .gen = &k_gen,
#endif
    .menu = k_menu,
    .menu_count = (int)(sizeof(k_menu) / sizeof(k_menu[0])),
    .init = init,
    .leave = leave,
    .apply_option = apply_option,
    .set_interp = mmx_motion_set,
    .after_load = after_load,
    .set_wide_extra = mmx_wide_set_extra,
    .wide_bars = mmx_margin_bars,
    .trace_objects = mmx_margin_trace_objects,
    .after_image = mmx_glow_after_frame,
    .present_image = mmx_glow_image,
    .present = mmx_glow_present,
    .msu_init = msu_init,
    .msu_set_enabled = mmx_msu_set_enabled,
    .msu_after_frame = mmx_msu_after_frame,
    .msu_spc_stale = mmx_msu_spc_stale,
    .msu_after_load = mmx_msu_after_load,
    .save_init = save_init,
    .save_set_auto = mmx_save_set_auto,
    .save_exists = mmx_save_exists,
    .save_after_frame = mmx_save_after_frame,
    .save_load = mmx_save_load,
    .save_summary = save_summary,
    /* Laço de espera: $00:8103: LDA $09CE; BEQ, até o NMI. */
    .overclock_factor = 3,
    .mode_addr = 0x7E00D0,
    .idle_first = 0x008103,
    .idle_last = 0x008108,
    .logical_frame_addr = 0x7E09CB, /* contador de quadros lógicos do escalonador */
    .compare_mask = mmx_cx4_compare_mask,
    .frame_done = mmx_cx4_frame_done,
    .compare_report = mmx_cx4_compare_report,
};

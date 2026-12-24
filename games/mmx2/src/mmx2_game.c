/*
 * Mega Man X2: o módulo do jogo para o programa do hub
 * (backends/snes/app/snes_game.h). O chip Cx4 do cartucho fica em
 * backends/snes/cx4.
 */
#include "mmx2_game.h"

#include <stdio.h>
#include <string.h>

#include "cx4/cx4.h"
#include "mmx2_glow.h"
#include "mmx2_items.h"
#include "mmx2_wide.h"
#include "mmx_cx4_compare.h"
#include "mmx_cx4_sprites.h"
#include "mmx_diff.h"
#include "mmx_margin.h"
#include "mmx_motion.h"
#include "mmx_msu.h"
#include "mmx_save.h"
#include "mmx_wide.h"
#include "ui/i18n.h"

/* Texto do games/mmx2/config/rom.toml, embutido pelo CMake (k_mmx2_rom_toml). */
#include "mmx2_rom_toml.h"

#ifdef MMX2_HAS_GEN
SNES_GEN_DECLARE(mmx2, k_gen);
#endif

/* --- MSU-1 ------------------------------------------------------------------ */

/* As músicas são os blocos $11 a $31 da tabela em $09:8000. A faixa é a
 * música menos $11 (no X1, menos $10): conferido pelo som contra um pacote
 * real (docs/context/mmx2-motor.md). A $11, da abertura, fica no SPC. */
static const MmxMsuGame k_msu = {
    .id = "mmx2",
    .play_scene = 0x008465,
    .hook_new_song = 0x00847A,
    .hook_restart = 0x008486,
    .upload_song = 0x008476,
    .enqueue_stop = 0x0084F5,
    .ram_queue = 0x09A2,
    .ram_queue_wr = 0x09D3,
    .first_song = 0x12,
    .last_song = 0x31,
    .track_base = 0x11,
};

static void msu_init(const Options *o, const char *default_dir) { mmx_msu_init(&k_msu, o, default_dir); }

/* --- dificuldade ------------------------------------------------------------- */

static const MmxDiffGame k_diff = {
    .hook_x_damage = {0x08D9E0, 0x08DC0B}, /* LDA $09FF */
    .hook_enemy_damage = 0x08DB02,         /* SBC $F3A4,y */
    .damage_table = 0xF3A4,
    .enemies = 0x0D18,
    .enemy_count = 15,
};

/* --- salvamento automático ---------------------------------------------------- */

#define RAM_STAGE 0x1FAD
#define RAM_XHUNTER_STAGE 0x1FAE /* fase dos X-Hunters em que está (0 a 4), depois dos oito chefes */
#define RAM_SPECIAL 0x1FB1
#define RAM_LIVES 0x1FB3
#define RAM_TANKS 0x1FB6      /* 4 sub-tanques: $80 = tem, mais a energia */
#define RAM_WEAPONS 0x1FBB    /* 8 armas, 2 bytes cada: bit 6 = tem (chefe vencido) */
#define RAM_GIGA_CRUSH 0x1FCB /* $40 com a peça do corpo */
#define RAM_RADAR 0x1FCD      /* $40 com o capacete */
#define RAM_BUSTER 0x1FCF
#define RAM_UPGRADES 0x1FD0   /* bits 0-3 armadura, 4-7 sub-tanques */
#define RAM_MAX_HP 0x1FD1
#define RAM_INTRO 0x1FD2      /* $40 = fase de introdução concluída */
#define RAM_HEARTS 0x1FD3
#define RAM_HUNTERS 0x1FD6    /* os três X-Hunters: bit 7, ainda não apareceu; 0, vencido; senão, a fase */
#define WEAPON_OWNED 0x40

enum { SAVE_UPGRADES, SAVE_HEARTS, SAVE_BOSSES, SAVE_INTRO, SAVE_HUNTER, SAVE_XSTAGE = SAVE_HUNTER + 3 };

static void save_read(const uint8_t *r, uint8_t *v) {
  v[SAVE_UPGRADES] = r[RAM_UPGRADES];
  v[SAVE_HEARTS] = r[RAM_HEARTS];
  for (int i = 0; i < 8; i++)
    if (r[RAM_WEAPONS + 2 * i] & WEAPON_OWNED) v[SAVE_BOSSES] |= (uint8_t)(1u << i);
  v[SAVE_INTRO] = r[RAM_INTRO] ? 0x40 : 0;
  memcpy(v + SAVE_HUNTER, r + RAM_HUNTERS, 3);
  v[SAVE_XSTAGE] = r[RAM_XHUNTER_STAGE];
}

/* O que o decodificador da senha escreve ($00:F229-$F2EC e $00:F3A4). */
static void save_write(uint8_t *r, const uint8_t *v) {
  r[RAM_SPECIAL] = 0;
  r[RAM_UPGRADES] = v[SAVE_UPGRADES];
  memset(r + RAM_TANKS, 0, 4);
  int t = 0;
  for (int bit = 7; bit >= 4; bit--)
    if (v[SAVE_UPGRADES] & (1u << bit)) r[RAM_TANKS + t++] = 0x80; /* sub-tanque vazio */
  r[RAM_HEARTS] = v[SAVE_HEARTS];
  r[RAM_MAX_HP] = (uint8_t)(0x10 + 2 * mmx_save_bits(v[SAVE_HEARTS]));
  for (int i = 0; i < 8; i++) r[RAM_WEAPONS + 2 * i] = (v[SAVE_BOSSES] >> i) & 1 ? WEAPON_OWNED : 0;
  r[RAM_GIGA_CRUSH] = v[SAVE_UPGRADES] & 0x04 ? WEAPON_OWNED : 0;
  r[RAM_RADAR] = v[SAVE_UPGRADES] & 0x01 ? WEAPON_OWNED : 0;
  r[RAM_BUSTER] = 0x40;
  r[RAM_INTRO] = v[SAVE_INTRO] ? 0x40 : 0;
  memcpy(r + RAM_HUNTERS, v + SAVE_HUNTER, 3);
  r[RAM_XHUNTER_STAGE] = v[SAVE_XSTAGE];
  r[RAM_LIVES] = 2;
  r[RAM_STAGE] = 0;
}

static const MmxSaveGame k_save = {
    .id = "mmx2",
    .field_count = 8,
    .fields = {"upgrades", "hearts", "bosses", "intro", "hunter1", "hunter2", "hunter3", "xstage"},
    .keeps = {0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 0, 0},
    .read = save_read,
    .write = save_write,
    .ram_mode = 0x00D0,
    .hook_wait = 0x00816B,
    .hook_logo = 0x0082ED,  /* JSR $8363: botão apertado na abertura? */
    .logo_exit = 0x008348,
    .hook_title = 0x00835C, /* JMP $8815 */
    .password_accepted = 0x009216,
    .hook_password_screen = 0x00922C, /* JSR $EDCB */
    .after_password_screen = 0x00922F,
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
    {MENU_ITEM_CHOICE, "Dificuldade", "mmx2.difficulty", mmx_diff_values, mmx_diff_labels, MMX_DIFF_DEFAULT, 0, NULL},
    {MENU_ITEM_HEADER, "Melhorias", NULL, NULL, NULL, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Widescreen", "mmx2.widescreen", k_off_on, k_no_yes, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Itens da fase", "mmx2.widescreen.items", k_off_on, k_no_yes, 1, 0, NULL,
     "Com widescreen: na margem, o que falta pegar na fase."},
    {MENU_ITEM_CHOICE, "120 fps", "video.interpolation", k_off_on, k_no_yes, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Sprites sem limite", "video.sprite_unlimited", k_off_on, k_no_yes, 0, 0, NULL,
     "Mostra todos os sprites de cada linha: nada some nas cenas cheias."},
    {MENU_ITEM_CHOICE, "Salvamento automático", "mmx2.autosave", k_off_on, k_no_yes, 0, 0, NULL,
     "Grava o progresso ao pegar um item e ao vencer um chefe."},
    {MENU_ITEM_HEADER, "Aprimoramentos visuais", NULL, NULL, NULL, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Brilho dos tiros", "mmx2.visual.glow", mmx_glow_values, mmx_glow_labels, 0, 0, NULL,
     "Os tiros do X brilham com a própria cor e deixam rastro."},
    {MENU_ITEM_CHOICE, "Brilho dos inimigos", "mmx2.visual.glow_world", k_off_on, k_no_yes, 0, 0, NULL,
     "Tiros dos inimigos, explosões e itens também brilham."},
    {MENU_ITEM_CHOICE, "Aura da carga", "mmx2.visual.charge_aura", k_off_on, k_no_yes, 0, 0, NULL,
     "Enquanto o tiro carrega, o X brilha em volta na cor da carga."},
    {MENU_ITEM_CHOICE, "Rastro do dash", "mmx2.visual.dash_trail", k_off_on, k_no_yes, 0, 0, NULL,
     "No dash, imagens do X ficam para trás."},
    {MENU_ITEM_CHOICE, "Luz no cenário", "mmx2.visual.scene_light", k_off_on, k_no_yes, 0, 0, NULL,
     "Tiros, carga e explosões iluminam o cenário em volta."},
    {MENU_ITEM_CHOICE, "Cenário que brilha", "mmx2.visual.glow_scenery", k_off_on, k_no_yes, 0, 0, NULL,
     "Lava, fios e luzes do cenário brilham em algumas fases."},
    {MENU_ITEM_CHOICE, "Profundidade", "mmx2.visual.depth", k_off_on, k_no_yes, 0, 0, NULL,
     "O fundo distante fica suave e enevoado, como se estivesse longe."},
    {MENU_ITEM_CHOICE, "Sombra do X", "mmx2.visual.x_shadow", k_off_on, k_no_yes, 0, 0, NULL,
     "Tiros e explosões perto do X projetam a sombra dele no cenário."},
};

/* --- opções ------------------------------------------------------------------- */

static void init(const Options *o) {
  cx4_hooks_clear();
  mmx2_wide_reset();
  mmx2_wide_init();
  mmx_diff_init(&k_diff);
  mmx_diff_set(options_get(o, "mmx2.difficulty", "normal"));
  mmx_glow_reset();
  mmx_glow_init(&g_mmx2_glow);
  mmx_glow_load_options(o, "mmx2");
  mmx_cx4_sprites_init(MMX2_LIST_OBJECT);
  mmx_motion_init(mmx_cx4_playing);
  mmx_items_init(mmx2_items_missing);
  mmx_items_set_enabled(options_get_bool(o, "mmx2.widescreen.items", true));
  mmx_margin_set_bars(options_get_bool(o, "mmx2.widescreen.bars", true));
  mmx_margin_set_hud_edge(strcmp(options_get(o, "mmx2.widescreen.hud", "edge"), "center") != 0);
}

static void leave(void) {
  mmx_glow_off();
  mmx_items_leave();
  mmx_motion_set(false);
  mmx2_wide_leave();
  cx4_hooks_clear();
}

static void apply_option(const Options *o, const char *key) {
  if (strcmp(key, "mmx2.difficulty") == 0) mmx_diff_set(options_get(o, key, "normal"));
  if (strcmp(key, "mmx2.widescreen.items") == 0) mmx_items_set_enabled(options_get_bool(o, key, true));
  mmx_glow_apply_option(o, key);
}

static void after_load(void) {
  mmx_cx4_sprites_reset();
  mmx_motion_reset();
  mmx2_wide_after_load();
}

const SnesGame g_mmx2_game = {
    .id = "mmx2",
    .title = "Mega Man X2",
    .rom_toml = k_mmx2_rom_toml,
#ifdef MMX2_HAS_GEN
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
    /* Laço de espera do X2: $00:8100: LDA $09CE; BEQ, até o NMI. */
    .overclock_factor = 3,
    .mode_addr = 0x7E00D0,
    .idle_first = 0x008100,
    .idle_last = 0x008105,
    .logical_frame_addr = 0x7E09CB, /* contador de quadros lógicos do escalonador */
    .compare_mask = mmx_cx4_compare_mask,
    .frame_done = mmx_cx4_frame_done,
    .compare_report = mmx_cx4_compare_report,
};

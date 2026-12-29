/*
 * Mega Man X (X1): o módulo do jogo para o programa do hub
 * (backends/snes/app/snes_game.h).
 */
#include <stdio.h>
#include <string.h>

#include "frame_compare.h"
#include "mmx1_game.h"
#include "mmx1_glow.h"
#include "mmx1_items.h"
#include "mmx1_sprites.h"
#include "mmx1_wide.h"
#include "input/input.h"
#include "mmx_diff.h"
#include "mmx_margin.h"
#include "mmx_motion.h"
#include "mmx_msu.h"
#include "mmx_rumble.h"
#include "mmx_save.h"
#include "mmx_wheel.h"
#include "mmx_wide.h"
#include "snes_frame.h"
#include "ui/i18n.h"
#include "video/glow_fx.h"

/* Texto do games/mmx1/config/rom.toml, embutido pelo CMake (k_mmx1_rom_toml). */
#include "mmx1_rom_toml.h"

#ifdef MMX1_HAS_GEN
SNES_GEN_DECLARE(mmx1, k_gen);
#endif

/* --- comparador por quadro ------------------------------------------------- */

static unsigned long g_irq_timing_frames, g_slot6_timing_frames, g_nmi_flag_frames, g_nmi_count_frames;

static void compare_report(void) {
  fprintf(stderr, "mmx1: ignorados por temporização: $0BA0 (cadeia de IRQ) em %lu quadros, "
          "slot 6 em %lu quadros, $0B9D/$A0 (fim do laço do escalonador) em %lu quadros, "
          "$0B9E (NMI na virada do quadro) em %lu quadros\n",
          g_irq_timing_frames, g_slot6_timing_frames, g_nmi_flag_frames, g_nmi_count_frames);
}

/* Comparador por quadro: o que não importa no fim de um quadro do X1
 * (ver docs/context/mmx1-escalonador.md). */
static void mark_dead_stacks(const uint8_t *wram, uint8_t *ignore) {
  /* Pilha do escalonador e das tarefas: o que fica abaixo do S é lixo de
   * interrupções e chamadas antigas, e depende de quando o NMI caiu. */
  for (int slot = 0; slot < 7; slot++) {
    const uint8_t *t = wram + 0x30 + slot * 0x10;
    uint16_t top = (uint16_t)(t[6] | (t[7] << 8)); /* $36,x: topo */
    uint16_t base = (uint16_t)(top - 0x3F);
    uint16_t live = (uint16_t)(t[4] | (t[5] << 8)); /* $34,x: S salvo */
    uint16_t last_dead = t[0] == 2 && live >= base && live <= top ? live : top;
    if (top >= 0x013F && top <= 0x02BF) snes_compare_mark(ignore, 0x7E0000u + base, 0x7E0000u + last_dead);
  }
  snes_compare_mark(ignore, 0x7E02C0, 0x7E02FF); /* pilha do escalonador */
}

static void mmx1_compare_mask(const uint8_t *rom, const uint8_t *rec, const uint8_t *before,
                              uint8_t *ignore) {
  mark_dead_stacks(rom, ignore);
  mark_dead_stacks(rec, ignore);
  /* $0BA0: a cadeia de IRQ da tela terminou. Uma rotina nativa roda de uma
   * vez e a IRQ só é atendida quando ela volta; se demorar mais que o
   * intervalo entre duas IRQs, uma se perde e o NMI pula os uploads daquele
   * quadro (como um lag). É temporização, não lógica: conta à parte. */
  if (rom[0x0BA0] != rec[0x0BA0]) {
    g_irq_timing_frames++;
    snes_compare_mark(ignore, 0x7E0BA0, 0x7E0BA0);
  }
  /* Fim do laço do escalonador. $0B9D: o NMI grava $FF e o laço zera em
   * $8080CC, depois de passar por todos os slots. $A0: o slot em que o laço
   * está ($60 = slot 6, o descompressor, que fica com a CPU até o NMI). No
   * mesmo quadro lógico e sem tarefa dos slots 0 a 5 rodando, um lado ainda
   * percorrendo os slots e o outro já no fim (ou no slot 6) é temporização:
   * o código nativo chega lá antes. */
  bool loop_flag = rom[0x0B9D] != rec[0x0B9D] && (rom[0x0B9D] | rec[0x0B9D]) == 0xFF &&
                   (rom[0x0B9D] == 0 || rec[0x0B9D] == 0);
  bool loop_slot = rom[0xA0] != rec[0xA0] && (rom[0xA0] == 0x60 || rec[0xA0] == 0x60);
  if (loop_flag || loop_slot) {
    g_nmi_flag_frames++;
    snes_compare_mark(ignore, 0x7E0B9D, 0x7E0B9D);
    snes_compare_mark(ignore, 0x7E00A0, 0x7E00A0);
  }
  /* $0B9E conta NMIs. Cada quadro é comparado a partir do mesmo estado, então
   * uma diferença de 1 quer dizer que o NMI caiu antes da virada do quadro de
   * um lado e depois do outro (o código nativo chega antes a uma escrita em
   * $4200 que dispara o NMI). Se o handler fez algo diferente, aparece nos
   * outros bytes. */
  if ((uint8_t)(rom[0x0B9E] - rec[0x0B9E] + 1) <= 2 && rom[0x0B9E] != rec[0x0B9E]) {
    g_nmi_count_frames++;
    snes_compare_mark(ignore, 0x7E0B9E, 0x7E0B9E);
  }
  /* Estado do slot 6 (descompressor): rodando ou já terminado depende de
   * quanto ele andou até o NMI. */
  if ((rom[0x90] != rec[0x90] && (rom[0x90] == 3 || rec[0x90] == 3)) || rom[0xF4] != rec[0xF4]) {
    g_slot6_timing_frames++;
    snes_compare_mark(ignore, 0x7E0090, 0x7E009F);
    snes_compare_mark(ignore, 0x7E00F4, 0x7E00F4);
  }
  /* Descompressor do slot 6 ($F4 ligado): ele cede a vez conforme o momento
   * do NMI, então o quanto andou por quadro depende da temporização. A saída
   * vai para o banco $7F a partir de $7F0000 e pode passar de $7F8000; o
   * ponteiro de escrita fica em registrador. No banco $7F, um byte só é
   * ignorado se um dos lados ainda não o escreveu neste quadro (igual ao
   * início do quadro): a frente de escrita. Se os dois escreveram valores
   * diferentes, é divergência. */
  if (rom[0xF4] || rec[0xF4] || before[0xF4]) {
    snes_compare_mark(ignore, 0x7E0000, 0x7E0002); /* contadores do laço dele */
    snes_compare_mark(ignore, 0x7E00F5, 0x7E00FB);
    for (uint32_t i = 0x10000; i < 0x20000; i++)
      if (rom[i] != rec[i] && (rom[i] == before[i] || rec[i] == before[i]))
        snes_compare_mark(ignore, 0x7E0000 + i, 0x7E0000 + i);
  }
}

/* A lógica do quadro terminou se nenhuma tarefa dos slots 0 a 5 está rodando
 * (estado 3). O slot 6 é o descompressor, que roda até o NMI. */
static bool mmx1_frame_done(const uint8_t *wram) {
  for (int slot = 0; slot < 6; slot++)
    if (wram[0x30 + slot * 0x10] == 3) return false;
  return true;
}

/* --- depuração --------------------------------------------------------------- */

/* MMX_SOUND_TRACE: lista os comandos que o jogo põe na fila de som
 * ($0B72,x comando, $0B73,x parâmetro, escrita em $0BA3; ver mmx1-som.md). */
static void trace_sound_queue(long frame) {
  static int last = -1, last_song = -1;
  const uint8_t *ram = snes_frame_wram();
  if (ram[0xFFFD] != last_song) {
    fprintf(stderr, "som: quadro %ld musica=$%02X\n", frame, ram[0xFFFD]);
    last_song = ram[0xFFFD];
  }
  int wr = ram[0x0BA3] & 0x1E;
  if (last < 0) last = wr;
  while (last != wr) {
    fprintf(stderr, "som: quadro %ld cmd=$%02X param=$%02X\n", frame, ram[0x0B72 + last], ram[0x0B73 + last]);
    last = (last + 2) & 0x1E;
  }
}

/* MMX_SOUND_INJECT="quadro:cmd:param,...": põe comandos na fila de som
 * (experimentos com o driver do SPC). */
static void inject_sound(long frame, const char *spec) {
  while (spec && *spec) {
    long f;
    unsigned cmd, param;
    if (sscanf(spec, "%ld:%x:%x", &f, &cmd, &param) != 3) break;
    if (f == frame) {
      uint8_t *ram = snes_frame_wram();
      int x = ram[0x0BA3] & 0x1E;
      ram[0x0B72 + x] = (uint8_t)cmd;
      ram[0x0B73 + x] = (uint8_t)param;
      ram[0x0BA3] = (uint8_t)((x + 2) & 0x1E);
      fprintf(stderr, "som: quadro %ld injetado cmd=$%02X param=$%02X\n", frame, cmd, param);
    }
    spec = strchr(spec, ',');
    if (spec) spec++;
  }
}

/* --- MSU-1 ------------------------------------------------------------------ */

/* As músicas são os blocos $10 a $30 da tabela em $898000. Numeração
 * conferida pelo som contra um pacote real (docs/context/mmx1-som.md). */
static const MmxMsuGame k_msu = {
    .id = "mmx1",
    .play_scene = 0x8087B0,
    .hook_new_song = 0x8087C5,
    .hook_restart = 0x8087D1,
    .upload_song = 0x8087C1,
    .enqueue_stop = 0x808879,
    .ram_queue = 0x0B72,
    .ram_queue_wr = 0x0BA3,
    .first_song = 0x11,
    .last_song = 0x30,
    .track_base = 0x10,
};

static void msu_init(const Options *o, const char *default_dir) { mmx_msu_init(&k_msu, o, default_dir); }

/* --- dificuldade ------------------------------------------------------------- */

/* Vile na armadura, nas lutas que o roteiro decide (fase de introdução):
 * 127 de vida e o X não pode vencer nem morrer. No original a vida do X vai
 * de 3 em 3 até 1 e o roteiro paralisa o X; com dano 2x ele morre e volta ao
 * checkpoint, e com os inimigos 3x a armadura é destruída antes da hora e a
 * cena para. Enquanto ele está vivo, o dano fica o original nos dois sentidos. */
#define ENEMY_FIRST 0x0E68
#define ENEMY_COUNT 15
#define OBJ_ID_VILE_ARMOR 50

static bool scripted_fight(const uint8_t *ram) {
  for (int i = 0; i < ENEMY_COUNT; i++) {
    const uint8_t *o = ram + ENEMY_FIRST + i * 0x40;
    if (o[0] && o[0x0A] == OBJ_ID_VILE_ARMOR) return true;
  }
  return false;
}

static const MmxDiffGame k_diff = {
    .hook_x_damage = {0x849D50, 0x849F59}, /* LDA $0BCF */
    .hook_enemy_damage = 0x849E73,         /* SBC $EF37,y */
    .damage_table = 0xEF37,
    .enemies = ENEMY_FIRST,
    .enemy_count = ENEMY_COUNT,
    .scripted_fight = scripted_fight,
};

/* --- salvamento automático ---------------------------------------------------- */

#define RAM_STAGE 0x1F7A
#define RAM_SIGMA 0x1F7B      /* fases do Sigma concluídas */
#define RAM_ALL_BOSSES 0x1F7C /* $40 com os oito chefes vencidos (a senha escreve) */
#define RAM_HADOUKEN 0x1F7E
#define RAM_LIVES 0x1F80
#define RAM_TANKS 0x1F83      /* 4 sub-tanques: $80 = tem, mais a energia */
#define RAM_WEAPONS 0x1F88    /* 8 armas, 2 bytes cada: bit 6 = tem (chefe vencido) */
#define RAM_BUSTER 0x1F98
#define RAM_UPGRADES 0x1F99   /* bits 0-3 armadura, 4-7 sub-tanques */
#define RAM_MAX_HP 0x1F9A
#define RAM_INTRO 0x1F9B      /* $10 = fase de introdução concluída */
#define RAM_HEARTS 0x1F9C
#define WEAPON_OWNED 0x40

enum { SAVE_UPGRADES, SAVE_HEARTS, SAVE_BOSSES, SAVE_INTRO };

static void save_read(const uint8_t *r, uint8_t *v) {
  v[SAVE_UPGRADES] = r[RAM_UPGRADES];
  v[SAVE_HEARTS] = r[RAM_HEARTS];
  for (int i = 0; i < 8; i++)
    if (r[RAM_WEAPONS + 2 * i] & WEAPON_OWNED) v[SAVE_BOSSES] |= (uint8_t)(1u << i);
  v[SAVE_INTRO] = r[RAM_INTRO] ? 0x10 : 0;
}

/* O que o decodificador da senha escreve ($80F234-$80F2C7), a partir dos
 * mesmos quatro valores. */
static void save_write(uint8_t *r, const uint8_t *v) {
  r[RAM_UPGRADES] = v[SAVE_UPGRADES];
  memset(r + RAM_TANKS, 0, 4);
  int t = 0;
  for (int bit = 7; bit >= 4; bit--)
    if (v[SAVE_UPGRADES] & (1u << bit)) r[RAM_TANKS + t++] = 0x80; /* sub-tanque vazio */
  r[RAM_HEARTS] = v[SAVE_HEARTS];
  r[RAM_MAX_HP] = (uint8_t)(0x10 + 2 * mmx_save_bits(v[SAVE_HEARTS]));
  r[RAM_ALL_BOSSES] = v[SAVE_BOSSES] == 0xFF ? 0x40 : 0;
  for (int i = 0; i < 8; i++) r[RAM_WEAPONS + 2 * i] = (v[SAVE_BOSSES] >> i) & 1 ? WEAPON_OWNED : 0;
  r[RAM_BUSTER] = 0x40;
  r[RAM_HADOUKEN] = 0;
  r[RAM_INTRO] = v[SAVE_INTRO] ? 0x10 : 0;
  r[RAM_LIVES] = 2;
  r[RAM_SIGMA] = 0;
  r[RAM_STAGE] = 0;
}

static const MmxSaveGame k_save = {
    .id = "mmx1",
    .field_count = 4,
    .fields = {"upgrades", "hearts", "bosses", "intro"},
    .keeps = {0xFF, 0xFF, 0xFF, 0xFF},
    .read = save_read,
    .write = save_write,
    .ram_mode = 0x00D1,
    .hook_wait = 0x80810C,
    .hook_logo = 0x80863B,  /* JSR $86AC: botão apertado na abertura? */
    .logo_exit = 0x808695,
    .hook_title = 0x8086A9, /* JMP $8C4E */
    .password_accepted = 0x80932B,
    .hook_password_screen = 0x809341, /* JSR $EE85 */
    .after_password_screen = 0x809344,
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

/* --- onde o jogo está ---------------------------------------------------------- */

/* Os chefes na ordem das fases ($1F7A = 1 a 8). */
static const char *const k_bosses[9] = {
    "Launch Octopus", "Sting Chameleon", "Armored Armadillo", "Flame Mammoth",
    "Storm Eagle", "Spark Mandrill", "Boomer Kuwanger", "Chill Penguin",
    NULL,
};

static bool place(char *text, size_t n) {
  const uint8_t *r = snes_frame_wram();
  if (!r || r[0xD1] != 2 || r[0xD2] != 4) return false;
  int stage = r[0x1F7A];
  if (!stage) snprintf(text, n, "%s", tr("Introdução"));
  else if (stage <= 8) snprintf(text, n, "%s", k_bosses[stage - 1]);
  else snprintf(text, n, "Sigma %d", stage - 8);
  return true;
}

/* Numa fase, com a pessoa jogando: na demonstração do título a roda e a
 * vibração ficam de fora. */
static bool in_stage(const uint8_t *ram) { return mmx1_playing(ram) && ram[0x00D1] == 2; }

/* --- vibração ------------------------------------------------------------------- */

static const MmxRumbleGame k_rumble = {
    .playing = in_stage, .objects = &g_mmx1_glow, .hp = 0x0BCF, .fx_first = 0x1928, .fx_end = 0x1D08, .explosion = 0x02};

/* --- roda de armas ------------------------------------------------------------ */

static const char *const k_weapon_names[] = {
    "Homing Torpedo", "Chameleon Sting", "Rolling Shield", "Fire Wave",
    "Storm Tornado", "Electric Spark", "Boomerang Cutter", "Shotgun Ice",
};

static const MmxWheelGame k_wheel = {
    .playing = in_stage,
    .player = 0x0BA8,
    .cam_x = 0x1E4D,
    .cam_y = 0x1E50,
    .weapon = 0x0BDB,
    .weapons = 0x1F86,
    .hp = 0x0BCF,
    .max_hp = RAM_MAX_HP,
    .tanks = RAM_TANKS,
    .sound_queue = 0x0B72,
    .sound_queue_wr = 0x0BA3,
    .tank_sound = 0x0C,
    .count = 8,
    .names = k_weapon_names,
    .hook = 0x8199EB, /* LDA $36: L e R juntos? */
    .select_weapon = 0x819A32,
    .select_buster = 0x819A14,
    .gfx_table = 0x98C5,
    .pal_table = 0x8133,
    .pal_bank = 0x05,
    .icon_top = 0x6200,
    .icon_bottom = 0x6300,
};

/* --- menu -------------------------------------------------------------------- */

static const char *const k_off_on[] = {"off", "on", NULL};
static const char *const k_no_yes[] = {"Não", "Sim", NULL};

/* --- treino de chefes ----------------------------------------------------------- */

static const char *const k_training_weapons[] = {
    "Buster", "Homing Torpedo", "Chameleon Sting", "Rolling Shield", "Fire Wave",
    "Storm Tornado", "Electric Spark", "Boomerang Cutter", "Shotgun Ice", NULL,
};
/* Os pontos de retorno logo antes da porta do chefe. */
static const uint8_t k_training_return[8] = {2, 2, 2, 2, 2, 2, 2, 2};

/* Nenhum chefe vencido: as fases mudam com os que já caíram. As armas entram
 * na luta (training_refill). */
static void training_arm(bool full) {
  uint8_t v[MMX_SAVE_MAX_FIELDS] = {0};
  v[SAVE_UPGRADES] = full ? 0x0F : 0;
  v[SAVE_HEARTS] = full ? 0xFF : 0;
  v[SAVE_INTRO] = 0x10;
  mmx_save_load_values(v);
}

static void training_refill(bool weapons) { mmx_wheel_refill(weapons ? 8 : 0); }

static const SnesTraining k_training = {
    .boss_count = 8,
    .bosses = k_bosses,
    .weapons = k_training_weapons,
    .checkpoint = k_training_return,
    .mode = 0xD1,
    .submode = 0xD2,
    .stage = 0x1F7A,
    .return_point = 0x1F81,
    .boss = 0x1F0E,
    .hp = 0x0BCF,
    .confirm = 1u << SNES_B,
    .arm = training_arm,
    .refill = training_refill,
    .hold_weapon = mmx_wheel_hold,
};

static const MenuItem k_menu[] = {
    {MENU_ITEM_HEADER, "Jogo", NULL, NULL, NULL, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Dificuldade", "mmx1.difficulty", mmx_diff_values, mmx_diff_labels, MMX_DIFF_DEFAULT, 0, NULL},
    {MENU_ITEM_HEADER, "Melhorias", NULL, NULL, NULL, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Widescreen", "mmx1.widescreen", k_off_on, k_no_yes, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Itens da fase", "mmx1.widescreen.items", k_off_on, k_no_yes, 1, 0, NULL,
     "Com widescreen: na margem, o que falta pegar na fase."},
    {MENU_ITEM_CHOICE, "120 fps", "video.interpolation", k_off_on, k_no_yes, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Sprites sem limite", "video.sprite_unlimited", k_off_on, k_no_yes, 0, 0, NULL,
     "Mostra todos os sprites de cada linha: nada some nas cenas cheias."},
    {MENU_ITEM_CHOICE, "Salvamento automático", "mmx1.autosave", k_off_on, k_no_yes, 0, 0, NULL,
     "Grava o progresso ao pegar um item e ao vencer um chefe."},
    {MENU_ITEM_CHOICE, "Roda de armas", "mmx1.weapon_wheel", k_off_on, k_no_yes, 0, 0, NULL,
     "Analógico direito: troca de arma e usa sub-tanque sem pausar."},
    /* Remaster visual: efeitos novos por cima da imagem original. */
    {MENU_ITEM_HEADER, "Aprimoramentos visuais", NULL, NULL, NULL, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Brilho dos tiros", "mmx1.visual.glow", glow_level_values, glow_level_labels, 0, 0, NULL,
     "Os tiros do X brilham com a própria cor e deixam rastro."},
    {MENU_ITEM_CHOICE, "Brilho dos inimigos", "mmx1.visual.glow_world", k_off_on, k_no_yes, 0, 0, NULL,
     "Tiros dos inimigos, explosões e itens também brilham."},
    {MENU_ITEM_CHOICE, "Aura da carga", "mmx1.visual.charge_aura", k_off_on, k_no_yes, 0, 0, NULL,
     "Enquanto o tiro carrega, o X brilha em volta na cor da carga."},
    {MENU_ITEM_CHOICE, "Rastro do dash", "mmx1.visual.dash_trail", k_off_on, k_no_yes, 0, 0, NULL,
     "No dash, imagens do X ficam para trás."},
    {MENU_ITEM_CHOICE, "Luz no cenário", "mmx1.visual.scene_light", k_off_on, k_no_yes, 0, 0, NULL,
     "Tiros, carga e explosões iluminam o cenário em volta."},
    {MENU_ITEM_CHOICE, "Cenário que brilha", "mmx1.visual.glow_scenery", k_off_on, k_no_yes, 0, 0, NULL,
     "Lava, fios e luzes do cenário brilham em algumas fases."},
    {MENU_ITEM_CHOICE, "Profundidade", "mmx1.visual.depth", k_off_on, k_no_yes, 0, 0, NULL,
     "O fundo distante fica suave e enevoado, como se estivesse longe."},
    {MENU_ITEM_CHOICE, "Sombra do X", "mmx1.visual.x_shadow", k_off_on, k_no_yes, 0, 0, NULL,
     "Tiros e explosões perto do X projetam a sombra dele no cenário."},
};

/* --- opções ------------------------------------------------------------------- */

static void set_hud(const Options *o) {
  const char *hud = options_get(o, "mmx1.widescreen.hud", "edge");
  mmx_margin_set_hud_edge(strcmp(hud, "center") != 0);
}

static void init(const Options *o) {
  mmx1_wide_reset();
  mmx1_wide_init();
  mmx_items_init(mmx1_items_missing);
  mmx_diff_init(&k_diff);
  mmx_glow_reset();
  mmx_glow_init(&g_mmx1_glow);
  mmx_rumble_init(&k_rumble);
  mmx_glow_load_options(o, "mmx1");
  mmx_diff_set(options_get(o, "mmx1.difficulty", "normal"));
  mmx_wheel_init(&k_wheel);
  mmx_wheel_set_enabled(options_get_bool(o, "mmx1.weapon_wheel", false));
  mmx1_sprites_init();
  mmx_motion_init(mmx1_playing);
  mmx_margin_set_bars(options_get_bool(o, "mmx1.widescreen.bars", true));
  mmx_items_set_enabled(options_get_bool(o, "mmx1.widescreen.items", true));
  set_hud(o);
}

/* De volta ao hub: outro jogo pode vir em seguida. */
static void leave(void) {
  mmx_wheel_set_enabled(false);
  mmx_glow_off();
  mmx_motion_set(false);
  mmx1_wide_leave();
  mmx_items_leave();
}

static void apply_option(const Options *o, const char *key) {
  const char *k = key + 5; /* depois de "mmx1." */
  if (strcmp(k, "difficulty") == 0) mmx_diff_set(options_get(o, key, "normal"));
  if (strcmp(k, "widescreen.items") == 0) mmx_items_set_enabled(options_get_bool(o, key, true));
  if (strcmp(k, "weapon_wheel") == 0) mmx_wheel_set_enabled(options_get_bool(o, key, false));
  mmx_glow_apply_option(o, key);
}

static void after_load(void) {
  mmx_rumble_reset();
  mmx_wheel_reset();
  mmx1_sprites_reset();
  mmx_motion_reset();
  mmx1_wide_after_load();
}

const SnesGame g_mmx1_game = {
    .id = "mmx1",
    .title = "Mega Man X",
    .rom_toml = k_mmx1_rom_toml,
#ifdef MMX1_HAS_GEN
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
    .after_image = mmx_glow_after_frame,
    .present_image = mmx_glow_image,
    .present = mmx_glow_present,
    .wheel_enabled = mmx_wheel_enabled,
    .wheel_update = mmx_wheel_update,
    .wheel_select = mmx_wheel_select,
    .wheel_draw = mmx_wheel_draw,
    .msu_init = msu_init,
    .msu_set_enabled = mmx_msu_set_enabled,
    .msu_after_frame = mmx_msu_after_frame,
    .msu_spc_stale = mmx_msu_spc_stale,
    .msu_after_load = mmx_msu_after_load,
    .msu_rewind = mmx_msu_rewind,
    .msu_rewind_end = mmx_msu_rewind_end,
    .rumble_set_enabled = mmx_rumble_set_enabled,
    .rumble_after_frame = mmx_rumble_after_frame,
    .place = place,
    .training = &k_training,
    .save_init = save_init,
    .save_set_auto = mmx_save_set_auto,
    .save_exists = mmx_save_exists,
    .save_after_frame = mmx_save_after_frame,
    .save_load = mmx_save_load,
    .save_summary = save_summary,
    /* Laço de espera do X1: $8080A1: LDA $0B9D; BEQ, até o NMI. */
    .overclock_factor = 3,
    .mode_addr = 0x7E00D1,
    .idle_first = 0x8080A1,
    .idle_last = 0x8080A6,
    .logical_frame_addr = 0x7E0B9B, /* contador de quadros lógicos do escalonador */
    .compare_mask = mmx1_compare_mask,
    .frame_done = mmx1_frame_done,
    .compare_report = compare_report,
    .trace_sound = trace_sound_queue,
    .inject_sound = inject_sound,
    .trace_objects = mmx_margin_trace_objects,
};

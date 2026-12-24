/* Widescreen do X2: ver mmx2_wide.h e docs/context/mmx2-motor.md. */
#include "mmx2_wide.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "cx4/cx4.h"
#include "mmx2_sprites.h"
#include "mmx_margin.h"
#include "mmx_wide.h"
#include "snes_frame.h"
#include "snes_hooks.h"

/* ---- desenho dos sprites ----------------------------------------------------
 * A CPU põe cada objeto numa vaga da lista do Cx4 ($00:D42A) e o programa do
 * chip o desdobra em peças. O chip recorta as peças em y, mas não em x: grava
 * só os 9 bits de baixo. No 4:3 não aparece, porque quem está longe da tela
 * nem entra na lista; com as checagens de "na tela?" alargadas, uma peça em
 * x 430 daria a volta e apareceria na margem esquerda. O gancho no chip faz
 * em x o mesmo recorte que ele faz em y. */
#define HOOK_LIST_OBJECT 0x00D42A
#define CX4_BUILD_OAM 0x028000 /* página 0 */
#define CX4_PIECE_X 0x72       /* R6 = x da peça, com sinal; vai gravar no OAM */
#define CX4_PIECE_SKIP 0xBD    /* próxima peça (o caminho do recorte em y) */
#define CX4_LIST 0x220         /* a lista na RAM do chip: 16 bytes por vaga */
#define CX4_LIST_COUNT 0x620
#define LIST_MAX 64
#define PIECE_MAX 16           /* tamanho da maior peça */

static bool s_hidden[LIST_MAX]; /* o objeto da vaga não mostra peças na margem */

static bool on_list_object(SnesHookCpu *c, void *u) {
  (void)u;
  if (mmx_wide_extra() <= 0) return false;
  int i = cx4_ram()[CX4_LIST_COUNT];
  if (i < LIST_MAX) s_hidden[i] = mmx_margin_hides(c, snes_hook_x(c));
  return false;
}

static bool on_chip_piece(void *u) {
  (void)u;
  int e = mmx_wide_extra();
  if (e <= 0) return false;
  int x = (int)cx4_hook_reg(6);
  if (x & 0x800000) x -= 0x1000000;
  unsigned i = (cx4_hook_reg(15) - CX4_LIST) >> 4;
  if (i < LIST_MAX && s_hidden[i]) e = 0; /* só o que o 4:3 mostraria */
  if (x > -PIECE_MAX - e && x < 256 + e) return false;
  cx4_hook_jump(CX4_PIECE_SKIP);
  return true;
}

/* ---- animação de tiles ------------------------------------------------------
 * O inimigo id 2 ($01:ACB9) não aparece: anima os tiles de um trecho da fase (a
 * superfície da lava do Flame Stag) e se apaga com a câmera fora da faixa dele
 * ($06:BB15, dois limites por parâmetro). Nascendo antes, ele se apagava antes
 * de a câmera chegar e não voltava: a lava ficava sem a superfície. A faixa
 * cresce o mesmo que a tela. */
#define HOOK_TILES_RANGE 0x01AD21 /* CMP $BB15,x (A = câmera; $BB17,x é o fim) */
#define TILES_RANGE_IN 0x01AD2B
#define TILES_RANGE_OUT 0x01AD35
#define TILES_RANGE_TABLE 0x06BB15

static uint16_t rom16(SnesHookCpu *c, uint32_t a) {
  return (uint16_t)(snes_hook_read8(c, a) | snes_hook_read8(c, a + 1) << 8);
}

static bool on_tiles_range(SnesHookCpu *c, void *u) {
  (void)u;
  int s = mmx_wide_spawn(), cam = snes_hook_a(c);
  if (mmx_wide_extra() <= 0) return false;
  uint32_t t = TILES_RANGE_TABLE + snes_hook_x(c);
  bool in = cam + s >= rom16(c, t) && cam - s < rom16(c, t + 2);
  snes_hook_jump(c, in ? TILES_RANGE_IN : TILES_RANGE_OUT);
  return true;
}

/* ---- a ROM ---- */

static const uint32_t k_onscreen[] = {
    0x00D81F, /* $00D813, K = 64 */
    0x00D840, /* $00D834, K = 96 */
    0x00D865, /* $00D859, K = 32 */
    0x00DDC1, /* $00DDB5, K = 32: a mais usada */
    0x01B104, /* $33 no lugar do x: o ponto de origem do objeto */
    0x02A4B5, /* $02A4A9 */
    0x038ABD, /* $038AB1 */
    0x03C6DD,
    0x07D6A1, /* $07D695 */
    0x07DEAC, /* $07DEA0 */
    0x299AC6,
    0x2AA939, /* troca de blocos do mapa ($2A:A800): o bloco vai para a tela também
               * na margem (portão da direita da sala do Sigma) */
    0,
};

/* Os que travam a câmera ao nascer sem olhar onde o X está: o subchefe da
 * Magna Centipede ($03:9E84) e o da Crystal Snail ($2A:CD84). Os outros que
 * mexem nela ($01:C31A, $07:E0A1, $01:CA9A, $29:8000...) esperam o X. Os outros
 * da lista são os chefes das oito fases: na revanche (fase 12) as salas são
 * coladas, e o chefe da sala vizinha nascia junto e carregava os gráficos dele
 * por cima dos do chefe da vez. */
static const uint8_t k_held_enemy_ids[] = {51, 83, 29, 30, 35, 52, 53, 56, 59, 60, 69, 0};

/* Eventos que se apagam ao nascer se o X ainda não passou de um x (o 12, na
 * fase da Wire Sponge, em x 1920, pede o X em 1728) e os dois irmãos dele,
 * que olham o y. */
static const uint8_t k_gated_event_ids[] = {12, 14, 15, 0};

/* Fases: 0 introdução, 1 a 8 chefes (1 Morph Moth, 2 Wire Sponge, 3 Bubble
 * Crab, 4 Flame Stag, 5 Magna Centipede, 6 Crystal Snail, 7 Overdrive Ostrich,
 * 8 Wheel Gator), 9 a 13 X-Hunters. A sala do chefe começa 8 px depois da
 * segunda porta (item 7 na lista da fase). */
#define STAGES 14
static const uint16_t k_boss_room_x[STAGES] = {
    0xFFFF, 5120, 6144, 3840, 3328, 7424, 5376, 7424, 3840, 2560, 2560, 3072, 0xFFFF, 0xFFFF,
};
/* Salas em que os X-Hunters esperam (portas id 17: a porta fica 8 px antes). A
 * fase do Bubble Crab não tem porta dessas. */
static const uint16_t k_hunter_room_x[STAGES] = {
    0xFFFF, 3840, 2816, 0xFFFF, 2048, 5632, 1792, 1280, 2816, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
};
static const int16_t k_map_end_x[STAGES] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, 2816, -1, -1, -1, -1};

/* Na fase, com a imagem da fase na tela (não a da arma nova, no fim dela). */
static bool playing(const uint8_t *ram) { return mmx2_playing(ram) && !mmx_margin_stage_exit(); }

static const MmxMarginGame k_margin = {
    .wide =
        {
            .column_left = 0x00B3FE,
            .column_right = 0x00B40F,
            .column_entry = 0x00B439,
            .column_return = 0x00B440,
            .stream_check = 0x00B3C6,
            .stream_continue = 0x00B3CB,
            .row_entry = 0x00B441,
            .row_return = 0x00B448,
            .ram_layer = 0x1FDE,
            .ram_layer_cam_x = 0x1FE0,
            .ram_layer_cam_y = 0x1FE2,
            .ram_vram_queue = 0x00A6,
            .ram_frame = 0x09CF,
            .spawn_left = 0x00DC73,
            .spawn_right = 0x00DC8D,
            .spawn_row_x = 0x00DCCF,
            .spawn_row_n = 0x00DCD4,
            .cam_trigger_left = 0x02EBA2, /* objeto $02:EB1C, checagem em $02:EB99 */
            .cam_trigger_right = 0x02EBA8,
            .onscreen = k_onscreen,
        },
    .ram_mode = 0x00D0,
    .ram_menu = 0x1F37,
    .ram_stage = 0x1FAD,
    .ram_player_hp = 0x09FF,
    .ram_boss_bar = 0x1F1F,
    .ram_cam_min_x = 0x1E66,
    .ram_cam_max_x = 0x1E68,
    .ram_cam_drawn = 0x00B5,
    .ram_bg2_mode = 0x1E99, /* índice da tabela $00:DF09, igual à do X1 */
    .ram_bg2_cam_x = 0x1E9D,
    .ram_spawn_cam_x = 0x1E5D,
    .ram_spawn_cam_y = 0x1E60,
    .ram_items = 0x1518,
    .item_door = 7,
    .ram_enemies = 0x0D18,
    .ram_events = 0x1D18,
    /* $00:DA22: base de tiles +$18 = $7F8200[g], paleta +$11 = $7F8300[g]. */
    .gfx_group_table = 0x06A34D,
    .hook_gfx_load = 0x00AEF4,
    .hook_gfx_event = 0x01FD85, /* CMP $00,x */
    .hook_enemy_update = 0x00D225, /* $00:D211: JMP ($FB8E,x) */
    .enemy_update_skip = 0x00D210,
    /* Os dois laços da fila de eventos: JSR ($F838,x). */
    .hook_event_update = {0x00D06E, 0x00D08F},
    .event_update_next = {0x00D071, 0x00D092},
    .held_enemy_ids = k_held_enemy_ids,
    .gated_event_ids = k_gated_event_ids,
    .boss_room_x = k_boss_room_x,
    .map_end_x = k_map_end_x,
    .stage_count = STAGES,
    .mirror_boss_rooms = true,
    .door_room_x = k_hunter_room_x,
    .playing = playing,
};

void mmx2_wide_init(void) {
  snes_hooks_add(HOOK_LIST_OBJECT, on_list_object, NULL);
  cx4_hooks_add(CX4_BUILD_OAM, CX4_PIECE_X, on_chip_piece, NULL);
  snes_hooks_add(HOOK_TILES_RANGE, on_tiles_range, NULL);
  mmx_margin_init(&k_margin);
}

void mmx2_wide_reset(void) {
  memset(s_hidden, 0, sizeof(s_hidden));
  mmx_margin_reset();
}

void mmx2_wide_after_load(void) {
  memset(s_hidden, 0, sizeof(s_hidden));
  mmx_margin_after_load();
}

void mmx2_wide_leave(void) {
  mmx_wide_set_extra(0);
  mmx2_wide_reset();
}

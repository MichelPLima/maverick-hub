/* Widescreen do X3: ver mmx3_wide.h e docs/context/mmx3-motor.md. */
#include "mmx3_wide.h"

#include <stddef.h>
#include <stdint.h>

#include "mmx_cx4_beam.h"
#include "mmx_cx4_sprites.h"
#include "mmx_margin.h"
#include "mmx_wide.h"
#include "snes_frame.h"
#include "snes_hooks.h"

/* ---- animação de tiles: a do X2 (mmx2_wide.c), em outro endereço ---- */
#define HOOK_TILES_RANGE 0x078557 /* CMP $BC6E,x (A = câmera; $BC70,x é o fim) */
#define TILES_RANGE_IN 0x078561
#define TILES_RANGE_OUT 0x078575
#define TILES_RANGE_TABLE 0x06BC6E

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
    0x00DFAB, /* $00DF9F, K = 32: a mais usada */
    0x02D596, /* $02D58A, K = 64 */
    0x02D61D, /* $02D611, K = 96 */
    0x02D642, /* $02D636, K = 32 */
    0x03A5F8, /* K = 128 */
    0x07993C, /* K = 56 */
    0x07B379, /* K = 64 */
    0x02C539, /* troca de blocos do mapa ($02:C400) */
    0,
};

/* Chefes e subchefes: nascem na posição da câmera, param o X e tomam a sala
 * assim que rodam, e a sala deles começa 32 a 160 px antes do ponto em que a
 * lista os põe. Com a margem nasciam com o X ainda no corredor (os chefes das
 * oito fases são 82 a 89; Bit, Byte e Vile, 70 a 73; no laboratório, 69, 74,
 * 81, 90, 91, 94, 99 e 101). Os outros travam a câmera ou trocam blocos do
 * mapa ao nascer: 44, 48, 57, 59, 66 e 98. O 39 é o subchefe da Neon Tiger:
 * recomeçando depois dele, nascia 48 px para trás da tela e prendia o X. */
static const uint8_t k_held_enemy_ids[] = {82, 83, 84, 85, 86, 87, 88, 89, 70, 71, 72, 73, 69, 74, 81, 90,
                                           91, 94, 99, 101, 44, 48, 57, 59, 66, 98, 39, 0};
/* Eventos que mexem na imagem assim que nascem, sem olhar onde o X está: cor
 * fixa, camadas da tela principal e base do BG2 (3, 9, 13, 14, 15, 16 e 30) ou
 * blocos do mapa (12 e 33). O 13 é o alarme que pisca em vermelho na fase de
 * introdução e o 16 o começo do chefe dela: recomeçando logo depois deles,
 * nasciam para trás da tela e a fase inteira escurecia. */
static const uint8_t k_gated_event_ids[] = {3, 9, 12, 13, 14, 15, 16, 30, 33, 0};

/* Fases: 0 introdução, 1 a 8 chefes (1 Blast Hornet, 2 Blizzard Buffalo, 3
 * Gravity Beetle, 4 Toxic Seahorse, 5 Volt Catfish, 6 Crush Crawfish, 7 Tunnel
 * Rhino, 8 Neon Tiger), 9 a do Vile, 10 a 14 laboratório do Doppler (11 e 14
 * são a segunda, com o Vile já vencido e sem; 12 a revanche; 13 o Sigma). A sala do chefe
 * começa 8 px depois da segunda porta (item 7 na lista da fase). Na revanche,
 * a do Blizzard Buffalo, a única com mais de uma tela. */
#define STAGES 16
static const uint16_t k_boss_room_x[STAGES] = {
    0xFFFF, 7936, 5888, 6656, 6144, 3328, 6144, 5888, 7424, 0xFFFF, 5632, 4352, 3328, 0xFFFF, 4864, 0xFFFF,
};
/* Salas entre duas portas id 17, no meio da fase (a porta fica 8 px antes):
 * nelas aparecem o Bit e o Byte. Na fase 9, a sala do Vile, entre portas de
 * chefe; na 14, a sala antes da do chefe, que trava a câmera na entrada. */
#define NO_ROOM 0xFFFF
static const uint16_t k_door_room_x[STAGES][2] = {
    {NO_ROOM, NO_ROOM}, {2560, 5888}, {2816, NO_ROOM}, {2304, 4608}, {2048, 4352}, {2560, NO_ROOM},
    {2304, 5376}, {2304, 4096}, {2560, 5376}, {2048, NO_ROOM}, {NO_ROOM, NO_ROOM}, {NO_ROOM, NO_ROOM},
    {NO_ROOM, NO_ROOM}, {NO_ROOM, NO_ROOM}, {4352, NO_ROOM}, {NO_ROOM, NO_ROOM},
};
/* Só a sala do Volt Kurageil (11): depois da parede direita vem outra área. */
static const int16_t k_map_end_x[STAGES] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 4864, -1, -1, -1, -1};
/* Câmera do BG2 com a do BG1 no começo do mapa, em x 256. */
static const int16_t k_bg2_start_x[STAGES] = {
    256, -512, 512, 256, 256, 0, 256, 512, 256, 256, 256, 512, 256, 0, 512, 0,
};

/* Chefes desenhados no BG2. Em volta do corpo o plano é vazio, e o
 * preenchimento das salas de chefe tomava esse vazio pelo fim do cenário e
 * refletia garras e pés deles na margem; no do Volt Kurageil há também o mar da
 * fase, que o 4:3 nunca alcança. Na margem só entra o corpo, que fica sempre no
 * mesmo x do plano (é a câmera do BG2 que anda):
 * - Maoh (inimigo 80, fim da introdução), com a câmera do BG2 em y 1024 ou mais
 *   (na explosão ela volta à cidade, em 512);
 * - Press Disposer (90) e Godkarmachine O'Inary (93), no primeiro laboratório;
 * - Volt Kurageil, na sala dele (fase 11, modo 12 do BG2). */
#define STAGE_KURAGEIL 11
#define KURAGEIL_ROOM_X 4352
static const struct {
  uint8_t enemy, bg2_cam_page; /* id e byte alto mínimo do y da câmera do BG2 */
  int16_t x0, x1;
} k_bg2_bosses[] = {{80, 4, 160, 352}, {90, 0, 384, 512}, {93, 0, 352, 512}};

static bool bg2_margin_range(const uint8_t *ram, int *x0, int *x1) {
  if (ram[0x1FAE] == STAGE_KURAGEIL) {
    *x0 = 64;
    *x1 = 192;
    return ram[0x1E99] == 12 && (ram[0x1E66] | ram[0x1E67] << 8) == KURAGEIL_ROOM_X;
  }
  for (unsigned o = 0x0D18; o < 0x0D18 + 15 * 0x40; o += 0x40) {
    if (!ram[o] || !(ram[o + 1] | ram[o + 2])) continue;
    for (unsigned i = 0; i < sizeof(k_bg2_bosses) / sizeof(k_bg2_bosses[0]); i++) {
      if (ram[o + 0x0A] != k_bg2_bosses[i].enemy || ram[0x1EA1] < k_bg2_bosses[i].bg2_cam_page) continue;
      *x0 = k_bg2_bosses[i].x0;
      *x1 = k_bg2_bosses[i].x1;
      return true;
    }
  }
  return false;
}

/* Telhado do Maoh: a luta fecha a câmera em x 6784 a 6912, no meio do telhado.
 * Durante a luta não há tarja (sala de chefe), e ela aparecia à esquerda assim
 * que a barra de vida dele sumia. */
static bool open_room(const uint8_t *ram) {
  return ram[0x1FAE] == 0 && (ram[0x1E66] | ram[0x1E67] << 8) == 6784;
}

/* Na fase, com a imagem da fase na tela (não a da arma nova, no fim dela). */
static bool playing(const uint8_t *ram) { return mmx_cx4_playing(ram) && !mmx_margin_weapon_screen(); }

static const MmxMarginGame k_margin = {
    .wide =
        {
            .column_left = 0x00B8D0,
            .column_right = 0x00B8E1,
            .column_entry = 0x00B90B,
            .column_return = 0x00B912,
            .stream_check = 0x00B898,
            .stream_continue = 0x00B89D,
            .row_entry = 0x00B913,
            .row_return = 0x00B91A,
            .ram_layer = 0x1FE2,
            .ram_layer_cam_x = 0x1FE4,
            .ram_layer_cam_y = 0x1FE6,
            .ram_vram_queue = 0x00A6,
            .ram_frame = 0x09CF,
            .spawn_left = 0x00DE5D,
            .spawn_right = 0x00DE77,
            .spawn_row_x = 0x00DEB9,
            .spawn_row_n = 0x00DEBE,
            .cam_trigger_left = 0x03DDFC,
            .cam_trigger_right = 0x03DE02,
            .onscreen = k_onscreen,
        },
    .ram_mode = 0x00D0,
    .ram_menu = 0x1F37,
    .ram_stage = 0x1FAE,
    .ram_player_hp = 0x09FF,
    .ram_boss_bar = 0x1F1F,
    .ram_cam_min_x = 0x1E66,
    .ram_cam_max_x = 0x1E68,
    .ram_cam_drawn = 0x00B5,
    .ram_bg2_mode = 0x1E99,
    .ram_bg2_cam_x = 0x1E9D,
    .ram_spawn_cam_x = 0x1E5D,
    .ram_spawn_cam_y = 0x1E60,
    .ram_items = 0x1518,
    .item_door = 7,
    .ram_enemies = 0x0D18,
    .ram_events = 0x1D18,
    /* Dados de cada inimigo em $06:E28E, 5 bytes por id: mapa de peças, grupo
     * de gráficos, caixa, vida e dano ($02:E15C). */
    .gfx_group_table = 0x06E28F,
    .gfx_group_stride = 5,
    .hook_gfx_load = 0x00B3B8,
    .hook_gfx_event = 0x39BFF3, /* CMP $00,x */
    .hook_enemy_update = 0x00DD24, /* $00:DD10: JMP ($FA2F,x) */
    .enemy_update_skip = 0x00DD0F,
    /* Os dois laços da fila de eventos: JSR ($F6CF,x). */
    .hook_event_update = {0x00DB6D, 0x00DB8E},
    .event_update_next = {0x00DB70, 0x00DB91},
    .hook_clear_enemies = 0x04D394,
    .clear_enemies_done = 0x04D3B0,
    .held_enemy_ids = k_held_enemy_ids,
    .gated_event_ids = k_gated_event_ids,
    .boss_room_x = k_boss_room_x,
    .map_end_x = k_map_end_x,
    .map_start_x = 256,
    .bg2_start_x = k_bg2_start_x,
    .bg2_layout = 0xEC00,
    .bg2_screens = 0xA600,
    .bg2_margin_range = bg2_margin_range,
    .open_room = open_room,
    .stage_count = STAGES,
    .mirror_boss_rooms = true,
    .door_room_x = k_door_room_x[0],
    .door_rooms = 2,
    .playing = playing,
    .before_render = mmx_cx4_beam_before_render,
};

void mmx3_wide_init(void) {
  mmx_cx4_clip_init(MMX3_LIST_OBJECT);
  mmx_cx4_beam_init();
  snes_hooks_add(HOOK_TILES_RANGE, on_tiles_range, NULL);
  mmx_margin_init(&k_margin);
}

void mmx3_wide_reset(void) {
  mmx_cx4_clip_reset();
  mmx_cx4_beam_reset();
  mmx_margin_reset();
}

void mmx3_wide_after_load(void) {
  mmx_cx4_clip_reset();
  mmx_cx4_beam_reset();
  mmx_margin_after_load();
}

void mmx3_wide_leave(void) {
  mmx_wide_set_extra(0);
  mmx3_wide_reset();
}

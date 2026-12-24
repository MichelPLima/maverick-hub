/* Widescreen do X1: ver mmx1_wide.h e docs/context/mmx1-widescreen.md.
 *
 * As regras são as de games/common (mmx_wide, a parte mecânica; mmx_margin, o
 * que as margens mostram). Aqui ficam os endereços e as listas da ROM, o
 * recorte dos sprites e as exceções de duas fases. */
#include "mmx1_wide.h"

#include <stddef.h>
#include <stdint.h>

#include "mmx_margin.h"
#include "mmx_wide.h"
#include "ppu_wide.h"
#include "snes_frame.h"
#include "snes_hooks.h"

#define RAM_MODE 0x00D1    /* 0 título e menus, 2 da seleção de fases em diante, 128 demonstração */
#define RAM_SUBMODE 0x00D2 /* com $D1 = 2: 0 seleção, 2 apresentação do chefe, 4 jogando, $0A game over (senha) */
#define RAM_MENU 0x1F24    /* não zero: tela de pausa (armas) por cima da fase; o jogo para os objetos ($80910D) */
#define RAM_STAGE 0x1F7A   /* fase: 0 introdução, 1-8 chefes (ordem das armas), 9+ Sigma */
#define RAM_ENEMIES 0x0E68 /* fila 3: 15 x $40 */
#define RAM_BG2_MODE 0x1E89
#define RAM_BG2_CAM_X 0x1E8D
#define OBJ_ID 0x0A
/* Peça de sprite: x + 16 < $10F (A = x + 16, x relativo à tela). */
#define HOOK_SPRITE_X 0x80D7AB     /* CMP #$010F */
#define SPRITE_X_YES 0x80D7B0
#define SEC_RTS 0x808B15           /* SEC; RTS: devolve "fora da tela" */
/* Desenho dos sprites de um objeto ($80D6A7, X = objeto; sai por $80D764 ou,
 * com o OAM cheio, por $80D765). As peças passam por $80D76A. */
#define HOOK_DRAW_OBJECT 0x80D6A7
#define HOOK_DRAW_END 0x80D764
#define HOOK_DRAW_FULL 0x80D765

static bool s_draw_hidden; /* o objeto em desenho não mostra peças na margem */

static uint16_t ram16(unsigned addr) {
  const uint8_t *r = snes_frame_wram();
  return (uint16_t)(r[addr] | (r[addr + 1] << 8));
}

/* Jogando de fato: fora disso (título, telas de texto, menus, senha,
 * seleção, apresentação do chefe, tela de pausa, tela da arma nova no fim da
 * fase) as telas são de 256 pixels. */
static bool playing(const uint8_t *ram) {
  if (mmx_margin_stage_exit()) return false;
  /* Só $D2 = 4: depois de um game over a tela de senha vem com $D2 = $0A e
   * mostrava o fundo verde dela nas margens. */
  return ((ram[RAM_MODE] == 2 && ram[RAM_SUBMODE] == 4) || ram[RAM_MODE] == 128) && !ram[RAM_MENU];
}

/* Gosma do subchefe do Spark Mandrill antes da luta: o evento id 13 a pinta
 * no BG2 quando o X desce para o corredor da arena e deixa o BG2 parado em
 * x $100, y $0400, no modo 12, até o subchefe se prender a ele (com a câmera
 * na arena). O tilemap dá a volta em 512 px: a gosma (x 33 a 110) cai em x 289
 * a 366 da tela, logo depois do 4:3, e aparecia inteira ou em parte na margem
 * direita, parada na tela enquanto o cenário andava (relato do Odin de
 * 24/12/2026). Nessa posição o BG2 não é desenhado nas margens. */
#define STAGE_SPARK_MANDRILL 6
#define RAM_BG2_CAM_Y 0x1E90
#define GOO_PARK_X 0x0100
#define GOO_PARK_Y 0x0400

static bool goo_parked(const uint8_t *r) {
  return playing(r) && r[RAM_STAGE] == STAGE_SPARK_MANDRILL && r[RAM_BG2_MODE] == 12 &&
         ram16(RAM_BG2_CAM_X) == GOO_PARK_X && ram16(RAM_BG2_CAM_Y) == GOO_PARK_Y;
}

/* Zero nas cenas de conversa (id 51, $88:A382): no fim ele sai correndo pela
 * direita e a cena só devolve o controle ao X quando a checagem o dá como fora
 * da tela. Na primeira fase do Sigma há um degrau em x ~400: no 4:3 ele some
 * antes (x 288), mas com S = 96 o limite vai para 384, ele bate no degrau em
 * x 379 e o X ficava paralisado para sempre (relato do Odin de 24/12/2026).
 * Com a parede na frente, além da borda do 4:3, ele conta como fora da tela.
 * A marca é a da colisão do quadro anterior: o jogo anda, checa e só depois
 * colide ($8491BE), então na checagem o x ainda está dentro da parede. */
#define ID_ZERO_SCENE 51
#define OBJ_COLLISION 0x2B /* bits 0 e 1: parede dos lados; bit 2: chão */

static bool zero_blocked_offscreen(unsigned obj, unsigned a, unsigned width) {
  if (obj < RAM_ENEMIES || obj >= RAM_ENEMIES + 15 * 0x40) return false;
  const uint8_t *o = snes_frame_wram() + obj;
  return o[OBJ_ID] == ID_ZERO_SCENE && a >= width && (o[OBJ_COLLISION] & 3) != 0;
}

/* ---- desenho dos sprites ---- */

static bool on_draw_object(SnesHookCpu *c, void *u) {
  (void)u;
  s_draw_hidden = mmx_margin_hides(c, snes_hook_x(c));
  return false;
}

static bool on_draw_end(SnesHookCpu *c, void *u) {
  (void)c;
  (void)u;
  s_draw_hidden = false;
  return false;
}

static bool on_sprite_x(SnesHookCpu *c, void *u) {
  (void)u;
  if (mmx_wide_extra() <= 0) return false;
  if (s_draw_hidden) {
    /* Só o que o 4:3 mostraria. */
    snes_hook_jump(c, snes_hook_a(c) < 0x10Fu ? SPRITE_X_YES : SEC_RTS);
    return true;
  }
  unsigned v = (unsigned)(snes_hook_a(c) + mmx_wide_extra()) & 0xFFFF;
  snes_hook_jump(c, v < 0x10Fu + 2u * (unsigned)mmx_wide_extra() ? SPRITE_X_YES : SEC_RTS);
  return true;
}

static const uint32_t k_onscreen[] = {
    0x80DDC0, /* $80DDB4, K = 32: a mais usada */
    0x82807A, /* $82806E, K = 64 */
    0x82809B, /* $82808F, K = 96 */
    0x8280C0, /* $8280B4, K = 32 */
    0x838954, /* $838948, K = 128 */
    0x839646, /* $83963A, K = 32 */
    /* Troca de blocos do mapa ($84:8000): só vai para a tela o bloco perto dela
     * (beira de 280 px); mais longe ele fica só no mapa, para a coluna nova. Na
     * margem a coluna já entrou: o bloco precisa ir para a tela. */
    0x848137,
    0,
};

/* Os que chamam $84:8000 no primeiro estado (o 3 é o pilar da arena do
 * subchefe do Spark Mandrill). */
static const uint8_t k_held_enemy_ids[] = {3, 20, 65, 100, 0};
/* O 13 é o evento da gosma do Spark Mandrill ($88:EBEE). */
static const uint8_t k_gated_event_ids[] = {13, 0};

static const uint16_t k_boss_room_x[9] = {
    0xFFFF, 7424, 7936, 5120, 7680, 6656, 7424, 0xFFFF /* Boomer Kuwanger: fase vertical, x sempre 0 */, 7680,
};
static const int16_t k_map_end_x[9] = {-1, -1, -1, -1, -1, -1, -1, 1792, -1};

static const MmxMarginGame k_margin = {
    .wide =
        {
            .column_left = 0x80B625,
            .column_right = 0x80B636,
            .column_entry = 0x80B660,
            .column_return = 0x80B667,
            .stream_check = 0x80B5ED,
            .stream_continue = 0x80B5F2,
            .row_entry = 0x80B668,
            .row_return = 0x80B66F,
            .ram_layer = 0x1FA1,
            .ram_layer_cam_x = 0x1FA3,
            .ram_layer_cam_y = 0x1FA5,
            .ram_vram_queue = 0x00A5,
            .ram_frame = 0x0B9E,
            .spawn_left = 0x80DC65,
            .spawn_right = 0x80DC7F,
            .spawn_row_x = 0x80DCC1,
            .spawn_row_n = 0x80DCC6,
            .cam_trigger_left = 0x81F72B, /* objeto $81F6AB, checagem em $81F722 */
            .cam_trigger_right = 0x81F731,
            .onscreen = k_onscreen,
            .force_offscreen = zero_blocked_offscreen,
        },
    .ram_mode = RAM_MODE,
    .ram_menu = RAM_MENU,
    .ram_stage = RAM_STAGE,
    .ram_player_hp = 0x0BCF,
    .ram_boss_bar = 0x1F0E,
    .ram_cam_min_x = 0x1E56, /* rotina da câmera em $80E0DE */
    .ram_cam_max_x = 0x1E58,
    .ram_cam_drawn = 0x00B4,
    .ram_bg2_mode = RAM_BG2_MODE,
    .ram_bg2_cam_x = RAM_BG2_CAM_X,
    .ram_spawn_cam_x = 0x1E4D, /* $80DC36 */
    .ram_spawn_cam_y = 0x1E50,
    .ram_items = 0x1628,
    .item_door = 7,
    .ram_enemies = RAM_ENEMIES,
    .ram_events = 0x1D08,
    /* O inimigo recebe ao nascer ($82827D) a base de tiles +$18 = $7F8200[g] e
     * a paleta +$11 = $7F8300[g], com g do segundo byte de
     * $86:A5E4 + (id - 1) * 2. */
    .gfx_group_table = 0x86A5E4,
    .hook_gfx_load = 0x80B22D,  /* rotina $80B15B, fora do código gerado */
    .hook_gfx_event = 0x83FDE1, /* CMP $00,x */
    .hook_enemy_update = 0x80D544, /* $80D530: JMP ($F8DD,x) */
    .enemy_update_skip = 0x80D506,
    /* Os dois laços da fila de eventos ($80D39B e $80D3BC; um ou o outro,
     * conforme $1F18): JSR ($F59A,x). */
    .hook_event_update = {0x80D3AB, 0x80D3CC},
    .event_update_next = {0x80D3AE, 0x80D3CF},
    .held_enemy_ids = k_held_enemy_ids,
    .gated_event_ids = k_gated_event_ids,
    .boss_room_x = k_boss_room_x,
    .map_end_x = k_map_end_x,
    .stage_count = 9,
    .playing = playing,
    .hide_bg2_margin = goo_parked,
};

void mmx1_wide_init(void) {
  snes_hooks_add(HOOK_SPRITE_X, on_sprite_x, NULL);
  snes_hooks_add(HOOK_DRAW_OBJECT, on_draw_object, NULL);
  snes_hooks_add(HOOK_DRAW_END, on_draw_end, NULL);
  snes_hooks_add(HOOK_DRAW_FULL, on_draw_end, NULL);
  mmx_margin_init(&k_margin);
}

void mmx1_wide_reset(void) {
  s_draw_hidden = false;
  mmx_margin_reset();
}

void mmx1_wide_after_load(void) {
  s_draw_hidden = false;
  mmx_margin_after_load();
}

void mmx1_wide_leave(void) {
  mmx_wide_set_extra(0);
  mmx1_wide_reset();
}

/* Widescreen do X1, do X2 e do X3, a parte mecânica: ver mmx_wide.h e
 * docs/context/mmx1-widescreen.md. Os endereços e os números de quadro nos
 * comentários são os do X1, onde cada caso apareceu. */
#include "mmx_wide.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "ppu_wide.h"
#include "snes_overclock.h"

/* Fila de cópias para a VRAM ($7EF000, índice em ram_vram_queue), descarregada
 * no NMI ($80B9F3 no X1, $08:8408 no X2). Se o índice passa de $0800 o NMI
 * fica num laço sem fim (CMP #$0800; BCS *) e o jogo trava (tela preta). O
 * original chega a $0280 (duas linhas de cada camada no READY); as cargas a
 * mais do widescreen precisam caber no que sobra. */
#define VRAM_QUEUE_MAX 0x0800
#define COLUMN_COST 0x88 /* coluna de 16 px: 2 x (4 + 64) */
#define ROW_COST 0xA0    /* linha de 288 px: 2 linhas de tiles em 2 telas do tilemap */
#define LAYER_BG2 0x5800
/* As linhas e colunas a mais rodam na CPU emulada, com a rotina do jogo, e no
 * console não existem: sem isto, subindo depressa por um poço a lógica perdia
 * um quadro em cada dois (Doppler 4 do X3, 24/12/2026); no trajeto
 * do Flame Stag, do X2, eram 30 quadros perdidos em 1200, e nenhum no 4:3.
 * O fator é o do trecho acelerado (snes_overclock.h). */
#define EXTRA_LOAD_SPEED 16

static const MmxWideGame *s_game;
static int s_extra;      /* pixels a mais de cada lado */
static int s_tiles;      /* o mesmo, em múltiplos de 16 (metatile) */
static int s_spawn;      /* o mesmo, em múltiplos de 32 (coluna de inimigos e folga do "na tela?") */
static int s_row_seg;    /* linha extra em andamento (0 = a original) */
static uint16_t s_row_x; /* x da linha original */
/* Depois de ligar ou alargar, a margem nova ainda não foi carregada: ela é
 * carregada aos poucos, no começo da carga de cada camada (on_stream_check). */
static bool s_fill[2][2];     /* [BG1/BG2][esquerda/direita] */
static int s_fill_done[2][2]; /* pixels da margem já carregados a partir da beira da tela */
/* Câmera de cada camada na carga anterior, para ver saltos (teleporte), e
 * em que quadro foi. */
static bool s_cam_known[2];
static bool s_was_static[2]; /* a camada estava no mapa fixo (layer_static) */
static uint16_t s_cam_last[2][2]; /* [camada][x/y] */
static uint32_t s_cam_frame[2];
#define CAMERA_JUMP 64
#define CAMERA_JUMP_GAP 8 /* quadros entre duas cargas da camada, no máximo */
/* ram_frame soma 1 em todo quadro (8 bits), inclusive na montagem da fase, em
 * que as cargas não rodam. Lido a cada quadro desenhado e em cada carga e
 * acumulado em 32 bits. */
static uint32_t s_frames;
static uint8_t s_frame_byte;
static uint16_t s_col_queue[16];
static int s_col_n;
/* y das colunas da fila: o carregador usa $02 como rascunho e não o devolve
 * (as colunas depois da primeira saíam de 256 px mais abaixo no mapa: um
 * bloco azul liso no céu do BG2 no começo da fase do Launch Octopus, visto em
 * 18/12/2026). */
static uint16_t s_col_y;
static uint32_t s_col_return; /* para onde ir depois da fila, se fomos nós que a começamos */
static bool s_render_hooks; /* ganchos de desenho registrados */

static uint16_t ram16(unsigned addr) {
  const uint8_t *r = snes_frame_wram();
  return (uint16_t)(r[addr] | (r[addr + 1] << 8));
}

static void set_ram16(unsigned addr, uint16_t v) {
  uint8_t *r = snes_frame_wram();
  r[addr] = (uint8_t)v;
  r[addr + 1] = (uint8_t)(v >> 8);
}

static int layer_index(void) { return ram16(s_game->ram_layer) == LAYER_BG2 ? 1 : 0; }
static bool screen_256(void) { return s_game->screen_256 && s_game->screen_256(); }
static bool layer_static(int layer) { return s_game->layer_static && s_game->layer_static(layer); }
static void note_game_load(int layer) {
  if (s_game->note_game_load) s_game->note_game_load(layer);
}

static uint32_t frame_now(void) {
  uint8_t v = snes_frame_wram()[s_game->ram_frame];
  s_frames += (uint8_t)(v - s_frame_byte);
  s_frame_byte = v;
  return s_frames;
}

void mmx_wide_frame(void) { frame_now(); }

/* ---- carga do tilemap ----------------------------------------------------- */

/* Coluna nova numa borda: x0 é a da tela original; carrega a do widescreen
 * (x0 deslocado de E). As do meio da margem, se ainda faltam, ficam para
 * on_stream_check. */
static bool on_column(SnesHookCpu *c, int side) {
  note_game_load(layer_index());
  if (s_extra <= 0 || screen_256() || layer_static(layer_index())) return false;
  uint16_t x0 = snes_hook_a(c);
  int dir = side ? 1 : -1;
  snes_hook_set_a(c, (uint16_t)(x0 + dir * s_tiles));
  return false;
}

/* Quanto ainda cabe na fila da VRAM neste quadro, deixando lugar para o que o
 * jogo ainda pode pôr nela depois desta camada: a coluna e uma linha (com as
 * duas extras) de cada camada que falta, mais as entradas pequenas ($10). */
static int vram_queue_room(int layer) {
  int reserve = (layer == 0 ? 2 : 1) * (COLUMN_COST + 3 * ROW_COST) + 0x80;
  return VRAM_QUEUE_MAX - reserve - (int)ram16(s_game->ram_vram_queue);
}

static bool on_column_left(SnesHookCpu *c, void *u) { (void)u; return on_column(c, 0); }
static bool on_column_right(SnesHookCpu *c, void *u) { (void)u; return on_column(c, 1); }

static bool on_column_return(SnesHookCpu *c, void *u) {
  (void)u;
  if (s_col_n > 0) {
    set_ram16(0x0002, s_col_y);
    set_ram16(0x0000, s_col_queue[--s_col_n]);
    snes_hook_jump(c, s_game->column_entry);
    return true;
  }
  if (s_col_return) {
    snes_overclock_section(1);
    snes_hook_jump(c, s_col_return);
    s_col_return = 0;
    return true;
  }
  return false;
}

/* A cada quadro, na carga de cada camada: se uma margem ainda não foi
 * preenchida, carrega as colunas dela pelo mesmo carregador de colunas do
 * jogo, só as que cabem na fila da VRAM (o resto fica para os quadros
 * seguintes), e volta para o fluxo normal. Carregar a margem inteira de uma
 * vez (6 colunas por camada) junto com as linhas do primeiro quadro de
 * rolagem passava de $0800 e travava o jogo (checkpoint 2 do Armored
 * Armadillo, 16/12/2026). Num quadro em que a câmera cruzou uma coluna
 * (A diferente de $00, ver $80B5FE) a coluna do jogo vem primeiro: a carga
 * da margem espera o próximo quadro. */
static bool on_stream_check(SnesHookCpu *c, void *u) {
  (void)u;
  if (s_extra <= 0 || s_col_n > 0 || s_col_return || screen_256()) return false;
  int layer = layer_index();
  if (layer_static(layer)) {
    s_cam_known[layer] = false;
    s_was_static[layer] = true;
    return false;
  }
  /* Saindo do mapa fixo, a margem tem o mapa fixo e não o da fase, e a
   * câmera da camada salta sem que se veja (s_cam_known ficou falso):
   * recarrega a margem. */
  if (s_was_static[layer]) {
    s_was_static[layer] = false;
    s_fill[layer][0] = s_fill[layer][1] = true;
    s_fill_done[layer][0] = s_fill_done[layer][1] = 0;
  }
  /* Salto da câmera (a queda para a seção de baixo na fase do Armored
   * Armadillo vai de x 7936 a 256): o jogo não recarrega nada, porque no
   * tilemap de 512 px as duas posições caem no mesmo lugar e as duas telas de
   * 256 px são escuras. As margens ficavam com os tiles da área de antes até
   * as linhas novas as cobrirem (relato do Odin, 16/12/2026). Recarrega a
   * margem da camada inteira. Só vale se a carga da camada rodou poucos
   * quadros antes: as cargas param enquanto o jogo monta a fase e o READY,
   * e ele mesmo põe a tela no tilemap; na primeira carga depois disso as
   * câmeras parecem saltar (na fase 1, BG2 de 0,256 para 8,591). O bloco
   * azul no céu que se via ali vinha do $02 estragado entre as colunas da
   * fila (s_col_y), não da recarga. A câmera anterior que o jogo guarda
   * ($1FA7) não serve: nos dois casos ele a iguala à nova. */
  uint16_t cx = ram16(s_game->ram_layer_cam_x), cy = ram16(s_game->ram_layer_cam_y);
  uint32_t now = frame_now();
  if (s_cam_known[layer] && now - s_cam_frame[layer] <= CAMERA_JUMP_GAP &&
      (abs((int16_t)(cx - s_cam_last[layer][0])) > CAMERA_JUMP ||
       abs((int16_t)(cy - s_cam_last[layer][1])) > CAMERA_JUMP)) {
    s_fill[layer][0] = s_fill[layer][1] = true;
    s_fill_done[layer][0] = s_fill_done[layer][1] = 0;
  }
  s_cam_known[layer] = true;
  s_cam_frame[layer] = now;
  s_cam_last[layer][0] = cx;
  s_cam_last[layer][1] = cy;
  if (snes_hook_a(c) != ram16(0x0000)) return false;
  int side = s_fill[layer][1] ? 1 : s_fill[layer][0] ? 0 : -1;
  if (side < 0) return false;
  int fit = vram_queue_room(layer) / COLUMN_COST;
  if (fit <= 0) return false;
  uint16_t cam = ram16(s_game->ram_layer_cam_x);
  int d = s_fill_done[layer][side];
  for (; d < s_tiles + 16 && s_col_n < fit && s_col_n < 16; d += 16)
    s_col_queue[s_col_n++] = side ? (uint16_t)(cam + 256 + d) : (uint16_t)(cam - 16 - d);
  if (d >= s_tiles + 16) {
    s_fill[layer][side] = false;
    s_fill_done[layer][side] = 0;
  } else {
    s_fill_done[layer][side] = d;
  }
  s_col_y = ram16(s_game->ram_layer_cam_y);
  set_ram16(0x0002, s_col_y);
  set_ram16(0x0000, s_col_queue[--s_col_n]);
  s_col_return = s_game->stream_continue;
  snes_overclock_section(EXTRA_LOAD_SPEED);
  snes_hook_jump(c, s_game->column_entry);
  return true;
}

static bool on_row_entry(SnesHookCpu *c, void *u) {
  (void)c;
  (void)u;
  if (s_row_seg == 0) {
    s_row_x = ram16(0x0000);
    note_game_load(layer_index());
  }
  return false;
}

/* A linha original cobre 18 metatiles a partir de x & ~15 (x = câmera): a
 * tela de 256 px mais um metatile, para a câmera no meio de um. Com
 * widescreen, roda a mesma rotina mais duas vezes: uma começando E pixels
 * antes da tela e outra terminando um metatile depois de E. Sem esse
 * metatile, com a câmera parada em x & 15 >= 10, a última coluna da direita
 * não recebia as linhas novas quando a câmera subia ou descia: um pedaço
 * velho de 16 px ficava ali e depois rolava para o meio da tela (terra sobre
 * o trilho na fase do Armored Armadillo, relato do Odin, 16/12/2026). Se a
 * fila da VRAM não tem lugar, as extras não rodam e a margem da camada é
 * recarregada por colunas nos quadros seguintes. */
static bool on_row_return(SnesHookCpu *c, void *u) {
  (void)u;
  if (s_extra <= 0 || (s_row_seg == 0 && (screen_256() || layer_static(layer_index())))) return false;
  int layer = layer_index();
  int room = VRAM_QUEUE_MAX - (layer == 0 ? COLUMN_COST + 3 * ROW_COST : 0) - 0x80 - (int)ram16(s_game->ram_vram_queue);
  if (s_row_seg < 2 && room < ROW_COST) {
    s_fill[layer][0] = s_fill[layer][1] = true;
    s_fill_done[layer][0] = s_fill_done[layer][1] = 0;
    s_row_seg = 2;
  }
  if (s_row_seg < 2) {
    s_row_seg++;
    int x = s_row_seg == 1 ? (int)s_row_x - s_tiles : (int)s_row_x + 256 + s_tiles + 16 - 288;
    if (x < 0) x = 0;
    set_ram16(0x0000, (uint16_t)x);
    if (s_row_seg == 1) snes_overclock_section(EXTRA_LOAD_SPEED);
    snes_hook_jump(c, s_game->row_entry);
    return true;
  }
  set_ram16(0x0000, s_row_x);
  if (s_row_seg) snes_overclock_section(1);
  s_row_seg = 0;
  return false;
}

/* "Objeto na tela?": as rotinas fazem x - câmera + K e comparam com 256 + 2K
 * (CMP #W; BCS fora). O gancho fica no CMP: soma a folga do widescreen dos
 * dois lados, desvia e deixa o carry como o CMP deixaria (algumas voltam com
 * ele para quem chamou). W e os dois caminhos saem da própria instrução. */
static bool on_onscreen(SnesHookCpu *c, void *u) {
  uint32_t cmp = *(const uint32_t *)u;
  if (s_extra <= 0) return false;
  unsigned width = snes_hook_read8(c, cmp + 1) | (unsigned)snes_hook_read8(c, cmp + 2) << 8;
  uint32_t in = cmp + 5, out_addr = (uint32_t)((int32_t)in + (int8_t)snes_hook_read8(c, cmp + 4));
  unsigned x = snes_hook_a(c), v = (x + (unsigned)s_spawn) & 0xFFFF;
  bool out = v >= width + 2u * (unsigned)s_spawn ||
             (s_game->force_offscreen && s_game->force_offscreen(snes_hook_dp(c), x, width));
  snes_hook_set_carry(c, out);
  snes_hook_jump(c, out ? out_addr : in);
  return true;
}

bool mmx_wide_add_to_a(SnesHookCpu *c, int delta) {
  if (s_extra > 0) snes_hook_set_a(c, (uint16_t)(snes_hook_a(c) + delta));
  return false;
}

static bool on_spawn_left(SnesHookCpu *c, void *u) { (void)u; return mmx_wide_add_to_a(c, -s_spawn); }
static bool on_spawn_right(SnesHookCpu *c, void *u) { (void)u; return mmx_wide_add_to_a(c, s_spawn); }
static bool on_spawn_row_x(SnesHookCpu *c, void *u) { (void)u; return mmx_wide_add_to_a(c, -s_spawn); }
static bool on_spawn_row_n(SnesHookCpu *c, void *u) { (void)u; return mmx_wide_add_to_a(c, 2 * s_spawn / 32); }

/* Gatilhos de câmera ($81F6AB; os que fazem a câmera descer ou subir para a seção
 * seguinte): surgem pela lista da fase como os inimigos, S px antes, e se
 * apagam se a caixa deles fica fora de câmera - 64 a câmera + 320. Surgindo
 * em câmera + 256 + S, o gatilho se apagava no mesmo quadro e a câmera não
 * acompanhava o X (fase do Chill Penguin: o X caía para fora da tela e
 * morria, ou subia para fora dela; relato do Odin de 16/12/2026). A janela
 * aceita S a mais de cada lado. No primeiro gancho A vira câmera - 64 - S; o
 * jogo soma $180 a isso, e o segundo põe mais 2S. */
static bool on_cam_trigger_left(SnesHookCpu *c, void *u) { (void)u; return mmx_wide_add_to_a(c, -s_spawn); }
static bool on_cam_trigger_right(SnesHookCpu *c, void *u) { (void)u; return mmx_wide_add_to_a(c, 2 * s_spawn); }

void mmx_wide_init(const MmxWideGame *g) {
  s_game = g;
  snes_hooks_add(g->column_left, on_column_left, NULL);
  snes_hooks_add(g->column_right, on_column_right, NULL);
  snes_hooks_add(g->column_return, on_column_return, NULL);
  snes_hooks_add(g->stream_check, on_stream_check, NULL);
  snes_hooks_add(g->row_entry, on_row_entry, NULL);
  snes_hooks_add(g->row_return, on_row_return, NULL);
  /* Os inimigos surgem além da margem e as checagens de "na tela?" aceitam a
   * margem: ver "Surgimento" em docs/context/mmx1-widescreen.md. */
  snes_hooks_add(g->spawn_left, on_spawn_left, NULL);
  snes_hooks_add(g->spawn_right, on_spawn_right, NULL);
  snes_hooks_add(g->spawn_row_x, on_spawn_row_x, NULL);
  snes_hooks_add(g->spawn_row_n, on_spawn_row_n, NULL);
  snes_hooks_add(g->cam_trigger_left, on_cam_trigger_left, NULL);
  snes_hooks_add(g->cam_trigger_right, on_cam_trigger_right, NULL);
  for (const uint32_t *p = g->onscreen; p && *p; p++) snes_hooks_add(*p, on_onscreen, (void *)p);
}

void mmx_wide_reset(void) {
  s_extra = s_tiles = s_spawn = 0;
  s_row_seg = 0;
  s_col_n = 0;
  s_col_return = 0;
  snes_overclock_section(1);
  memset(s_fill, 0, sizeof(s_fill));
  memset(s_fill_done, 0, sizeof(s_fill_done));
  memset(s_was_static, 0, sizeof(s_was_static));
  memset(s_cam_known, 0, sizeof(s_cam_known));
}

void mmx_wide_set_extra(int extra) {
  if (extra < 0) extra = 0;
  if (extra > 96) extra = 96;
  int tiles = (extra + 15) & ~15;
  if (tiles > s_tiles) {
    for (int l = 0; l < 2; l++) s_fill[l][0] = s_fill[l][1] = true;
    memset(s_fill_done, 0, sizeof(s_fill_done));
  }
  s_extra = extra;
  s_tiles = tiles;
  s_spawn = (extra + 31) & ~31;
  snes_frame_set_wide(extra);
  if (extra > 0) snes_frame_set_render_hooks(SNES_FRAME_HOOK_WIDE, s_game->before_render, s_game->after_render, NULL);
  else if (s_render_hooks) snes_frame_set_render_hooks(SNES_FRAME_HOOK_WIDE, NULL, NULL, NULL);
  s_render_hooks = extra > 0;
}

int mmx_wide_extra(void) { return s_extra; }
int mmx_wide_spawn(void) { return s_spawn; }

/* ---- HUD nas bordas ------------------------------------------------------- */

typedef struct Moved {
  int count;
  uint8_t entry[24];
  uint16_t word0[24];
  uint8_t high[24]; /* byte da tabela alta inteiro */
} Moved;

static Moved s_moved;

/* Sem barra, essas entradas são de outros objetos: só o x e a prioridade não
 * bastam. O X passando pela porta do chefe (prioridade 3) com peças em x 232
 * tinha o corpo levado para a borda. As barras são sempre peças grandes, sem
 * espelho, com a paleta 2 (vida e chefe) ou 3 (arma). */
static bool hud_entry(const uint16_t *oam, const uint8_t *high, int i, int x, uint8_t attr) {
  if ((oam[i * 2] & 0xFF) != x || (oam[i * 2] >> 8) >= 224) return false;
  if (oam[i * 2 + 1] >> 8 != attr) return false;
  /* Tabela alta: bit 8 de x (x >= 256 não é HUD) e tamanho. */
  return ((high[i >> 2] >> ((i & 3) * 2)) & 3) == 2;
}

static uint8_t s_keep[16]; /* entradas que a tarja não cobre */

void mmx_wide_hud_begin(void) {
  s_moved.count = 0;
  memset(s_keep, 0, sizeof(s_keep));
}

void mmx_wide_hud_move(int first, int last, int x, uint8_t attr, int dx) {
  uint16_t *oam = snes_frame_oam();
  uint8_t *high = snes_frame_high_oam();
  if (!oam || !high) return;
  for (int i = first; i <= last; i++) {
    if (!hud_entry(oam, high, i, x, attr)) continue;
    int bit = (i & 3) * 2;
    if (s_moved.count >= 24) return;
    s_moved.entry[s_moved.count] = (uint8_t)i;
    s_moved.word0[s_moved.count] = oam[i * 2];
    s_moved.high[s_moved.count] = high[i >> 2];
    s_moved.count++;
    unsigned nx = (unsigned)(x + dx) & 0x1FF;
    oam[i * 2] = (uint16_t)((oam[i * 2] & 0xFF00) | (nx & 0xFF));
    high[i >> 2] = (uint8_t)((high[i >> 2] & ~(1u << bit)) | ((nx >> 8) << bit));
    s_keep[i >> 3] |= (uint8_t)(1u << (i & 7));
  }
}

void mmx_wide_hud_end(void) { ppu_wide_set_keep(s_keep); }

void mmx_wide_hud_restore(void) {
  uint16_t *oam = snes_frame_oam();
  uint8_t *high = snes_frame_high_oam();
  if (!oam || !high) return;
  /* Ao contrário, para a tabela alta voltar ao byte original. */
  for (int k = s_moved.count - 1; k >= 0; k--) {
    int i = s_moved.entry[k];
    oam[i * 2] = s_moved.word0[k];
    high[i >> 2] = s_moved.high[k];
  }
  s_moved.count = 0;
}

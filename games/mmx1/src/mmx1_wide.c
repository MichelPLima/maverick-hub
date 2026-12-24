/* Widescreen do X1: ver mmx1_wide.h e docs/context/mmx1-widescreen.md. */
#include "mmx1_wide.h"

#include <stddef.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#include "ppu_wide.h"
#include "snes_frame.h"
#include "snes_hooks.h"

/* Carga do tilemap (BG1 e BG2 usam as mesmas rotinas). */
#define HOOK_COLUMN_LEFT 0x80B625  /* STA $00: coluna nova na borda esquerda (A = câmera) */
#define HOOK_COLUMN_RIGHT 0x80B636 /* STA $00: coluna nova na borda direita (A = câmera + 256) */
#define COLUMN_ENTRY 0x80B660      /* carrega uma coluna de 16 px em x = $00 */
#define HOOK_COLUMN_RETURN 0x80B667 /* RTS dela */
#define RAM_LAYER 0x1FA1            /* endereço do tilemap: $5000 BG1, $5800 BG2 */
#define RAM_CAM_X 0x1FA3            /* câmera da camada em carga */
#define RAM_CAM_Y 0x1FA5
#define RAM_CAM_MIN_X 0x1E56 /* limites da câmera do BG1 na sala (rotina em $80E0DE) */
#define RAM_CAM_MAX_X 0x1E58
#define RAM_CAM_DRAWN 0x00B4 /* câmera X que o NMI manda para o BG1 */
#define RAM_MODE 0x00D1      /* 0 título e menus, 2 da seleção de fases em diante, 128 demonstração */
#define LOCK_WINDOW 64       /* limites até 64 px um do outro: trava de cena */
#define RAM_SUBMODE 0x00D2   /* com $D1 = 2: 0 seleção, 2 apresentação do chefe, 4 jogando, $0A game over (senha) */
#define RAM_STAGE_STATE 0x00D3 /* com $D2 = 4: 0 e 2 READY, 4 jogando, 6 morte, 8 chefe vencido, $0A saída */
#define RAM_STAGE_STEP 0x00D4  /* com $D3 = $0A: 2 teletransporte, 4 escurecimento e tela da arma nova */
#define STAGE_EXIT 0x0A
#define RAM_BOSS_BAR 0x1F0E  /* objeto do chefe cuja barra de vida está na tela; 0 sem barra */
#define RAM_ITEMS 0x1628     /* fila de itens: 16 x $30 (+0 vivo, +5 x, +$0A id) */
#define ITEM_DOOR 7          /* porta (sala do chefe): ocupa de x - 8 a x + 24 */
#define DOOR_LEAF 16         /* uma folha da porta (a porta tem duas) */
#define RAM_STAGE 0x1F7A     /* fase: 0 introdução, 1-8 chefes (ordem das armas), 9+ Sigma */
#define RAM_MENU 0x1F24      /* não zero: tela de pausa (armas) por cima da fase; o jogo para os objetos ($80910D) */
#define HOOK_STREAM_CHECK 0x80B5ED  /* BEQ depois de ver se a câmera cruzou uma coluna */
#define STREAM_CONTINUE 0x80B5F2    /* segue para as linhas */
/* Fila de cópias para a VRAM ($7EF000, índice em $00A5), descarregada no NMI
 * ($80B9F3). Se o índice passa de $0800 o NMI fica num laço sem fim
 * ($80BA45: CMP #$0800; BCS *) e o jogo trava (tela preta). O original chega
 * a $0280 (duas linhas de cada camada no READY); as cargas a mais do
 * widescreen precisam caber no que sobra. */
#define RAM_VRAM_QUEUE 0x00A5
#define VRAM_QUEUE_MAX 0x0800
#define COLUMN_COST 0x88 /* coluna de 16 px: 2 x (4 + 64) */
#define ROW_COST 0xA0    /* linha de 288 px: 2 linhas de tiles em 2 telas do tilemap */
#define ROW_ENTRY 0x80B668         /* carrega uma linha de 288 px a partir de x = $00 */
#define HOOK_ROW_RETURN 0x80B66F   /* RTS dela */
/* Surgimento dos inimigos, por colunas de 32 px. */
#define HOOK_SPAWN_LEFT 0x80DC65   /* STA $00 (A = câmera) */
#define HOOK_SPAWN_RIGHT 0x80DC7F  /* STA $00 (A = câmera + 256) */
#define HOOK_SPAWN_ROW_X 0x80DCC1  /* STA $00 (A = câmera - 32): início da linha nova */
#define HOOK_SPAWN_ROW_N 0x80DCC6  /* STA $06 (A = 10 colunas) */
/* Peça de sprite: x + 16 < $10F (A = x + 16, x relativo à tela). */
#define HOOK_GFX_EVENT 0x83FDE1    /* CMP $00,x: o X passou do evento de carga de gráficos? (A = posição do X) */
#define GFX_EVENT_AXIS_X 5         /* X = 5: compara o x ($0BAD com +$05 do evento); 8 seria o y */
/* Gatilho de câmera (objeto $81F6AB): muda os limites da câmera quando o X
 * entra na caixa dele. Em $81F722 ele se apaga se a caixa está fora de
 * câmera - 64 a câmera + 320 (no eixo x). */
#define HOOK_CAM_TRIGGER_LEFT 0x81F72B  /* STA $08 (A = câmera - 64) */
#define HOOK_CAM_TRIGGER_RIGHT 0x81F731 /* STA $06 (A = câmera + 320) */
/* Atualização de um inimigo ($80D530, D = objeto): JMP ($F8DD,x) com X = id * 2.
 * $80D506 é um RTS do mesmo banco: volta para o laço sem rodar o objeto. */
#define HOOK_ENEMY_UPDATE 0x80D544
#define ENEMY_UPDATE_SKIP 0x80D506
/* Eventos (fila $1D08, 16 x $10): os dois laços ($80D39B e $80D3BC; um ou o
 * outro, conforme $1F18) chamam JSR ($F59A,x) com X = id * 2 e D = objeto. */
#define HOOK_EVENT_UPDATE 0x80D3AB
#define EVENT_UPDATE_NEXT 0x80D3AE
#define HOOK_EVENT_UPDATE_PRIO 0x80D3CC
#define EVENT_UPDATE_PRIO_NEXT 0x80D3CF
#define EVENT_FIRST 0x1D08
#define EVENT_END 0x1E08
#define RAM_SPAWN_CAM_X 0x1E4D /* câmera que o surgimento usa ($80DC36) */
#define RAM_SPAWN_CAM_Y 0x1E50
#define HOOK_SPRITE_X 0x80D7AB     /* CMP #$010F */
#define SPRITE_X_YES 0x80D7B0
#define SEC_RTS 0x808B15           /* SEC; RTS: devolve "fora da tela" */
/* Desenho dos sprites de um objeto ($80D6A7, X = objeto; sai por $80D764 ou,
 * com o OAM cheio, por $80D765). As peças passam por $80D76A. */
#define HOOK_DRAW_OBJECT 0x80D6A7
#define HOOK_DRAW_END 0x80D764
#define HOOK_DRAW_FULL 0x80D765
/* Inimigos (fila 3: 15 x $40 em $0E68) recebem ao nascer ($82827D) a base de
 * tiles +$18 = $7F8200[g] e a paleta +$11 = $7F8300[g], com g, o grupo de
 * gráficos do id, no segundo byte de $86:A5E4 + (id - 1) * 2. A tabela não
 * diz se o grupo está na VRAM: base 0 é válida (tile $100) e um grupo de
 * outra fase deixa o valor dele lá (ver "Gráficos antes do evento" em
 * docs/context/mmx1-widescreen.md). */
#define ENEMY_FIRST 0x0E68
#define ENEMY_END 0x1228
#define ENEMY_SIZE 0x40
#define OBJ_ID 0x0A
#define OBJ_PALETTE 0x11
#define OBJ_TILE_BASE 0x18
#define GFX_GROUP_TABLE 0x86A5E4
#define RAM_GFX_BASE 0x18200    /* $7F8200 */
#define RAM_GFX_PALETTE 0x18300 /* $7F8300 */
/* Carga de um grupo de gráficos ($80B15B, fora do código gerado): o STA
 * $7F8200,X com X = g e A = base. */
#define HOOK_GFX_LOAD 0x80B22D
#define RAM_STAGE_STATE_READY 4 /* $D3 abaixo disso: READY (começo da fase ou volta depois da morte) */

static int s_extra;      /* pixels a mais de cada lado */
static bool s_bars = true; /* mmx1.widescreen.bars */
static bool s_hud_edge = true; /* mmx1.widescreen.hud: barras nas bordas da tela larga */
static bool s_extra_hooks;     /* ganchos da HUD registrados */
static void hud_before_render(void *user);
static void hud_after_render(void *user);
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
/* $0B9E soma 1 em todo quadro (8 bits), inclusive na montagem da fase, em
 * que as cargas não rodam. Lido a cada quadro desenhado e em cada carga e
 * acumulado em 32 bits. */
#define RAM_FRAME 0x0B9E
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
static bool s_door[2];          /* porta vista em cada beira da sala travada (door_bars) */
static uint16_t s_door_room[2]; /* limites da câmera dessa sala */

static uint16_t ram16(unsigned addr) {
  const uint8_t *r = snes_frame_wram();
  return (uint16_t)(r[addr] | (r[addr + 1] << 8));
}

static void set_ram16(unsigned addr, uint16_t v) {
  uint8_t *r = snes_frame_wram();
  r[addr] = (uint8_t)v;
  r[addr + 1] = (uint8_t)(v >> 8);
}

static int layer_index(void) { return ram16(RAM_LAYER) == 0x5800 ? 1 : 0; }

/* Modo da câmera do BG2 ($1E89, índice da tabela $80DF08; rotina em
 * $80DEDB). No 12 a rotina é só um RTS: a fase move o BG2 por conta própria
 * (as nuvens da fase do Storm Eagle) e ele é um mapa fixo, posto inteiro de
 * uma vez; o jogo nunca carrega colunas nem linhas do mapa da fase nele. As
 * cargas a mais do widescreen gravavam ali pedaços de outra parte do mapa
 * (pista, grama, escuro), que ondulavam com as nuvens no meio da tela (relato
 * do Odin, 17/12/2026). Nesse modo o widescreen não carrega nada no BG2: o
 * mapa fixo dá a volta e já cobre as margens. */
#define RAM_BG2_MODE 0x1E89
#define BG2_MODE_STAGE 12
#define RAM_BG2_CAM_X 0x1E8D /* câmera X do BG2 */

/* Nem todo modo 12 é mapa fixo: na fase do Launch Octopus (navio da
 * superfície) o jogo carrega o BG2 pelos carregadores de colunas e linhas de
 * sempre (entradas $81 e $80 da fila da VRAM em $5800-$5FFF). Sem as cargas a
 * mais o navio acabava num corte reto na margem direita, e lá embaixo, na
 * máquina do fim da fase, a margem guardava pedaços velhos do navio (o
 * "barco todo quebrado" do relato do Odin, 18/12/2026). Fica fixo só enquanto
 * o jogo não carregou nada no BG2 desde que entrou no modo 12. */
static bool s_stage_streams; /* o jogo carregou coluna ou linha no BG2 neste modo 12 */
static bool playing(const uint8_t *ram);

/* Só jogando: a apresentação do chefe também usa o modo 12 e carrega o BG2.
 * A marca se apaga a cada quadro fora do modo 12 ou fora da fase
 * (hud_before_render). */
static void note_game_load(int layer) {
  const uint8_t *r = snes_frame_wram();
  if (layer == 1 && r[RAM_BG2_MODE] == BG2_MODE_STAGE && playing(r)) s_stage_streams = true;
}

/* Modo 6 ($80:DFDA, posto por $80:E018): redesenho do BG2. A câmera do BG2
 * salta para $1E8D, $1E90 + 256 e desce 16 px por quadro até $1E90, e o
 * carregador de linhas pinta uma tela de 256 px; no fim volta ao modo de
 * $1E8B. O evento do subchefe do Spark Mandrill (id 13, $88:EBEE) pinta
 * assim a gosma em duas metades, em x 0 e x $100, e depois põe o modo 12.
 * As cargas a mais da segunda metade (a margem direita, de $200 a $250, pela
 * recarga do salto da câmera, e a linha extra da direita) davam a volta no
 * tilemap de 512 px e apagavam as colunas 4 a 9, a metade esquerda da gosma
 * (relato do Odin, 21/12/2026). No redesenho o widescreen não carrega nada
 * no BG2, como no mapa fixo; se depois o modo for de rolagem, a margem é
 * recarregada (s_was_static).
 *
 * No último passo, $80:DFFE já devolve o modo de $1E8B (o 2) antes de
 * carregar a última linha, e o evento só põe o modo 12 depois da carga, no
 * mesmo quadro. Nesse quadro a camada parecia sair do mapa fixo e a margem
 * era recarregada com a câmera em $100: era isso que apagava as colunas.
 * Por isso o quadro seguinte ao último visto no modo 6 também conta como
 * redesenho (s_bg2_mode_last, atualizado em hud_before_render). */
#define BG2_MODE_REDRAW 6
static uint8_t s_bg2_mode_last; /* $1E89 no fim do quadro anterior */

static bool layer_static(int layer) {
  if (layer != 1) return false;
  uint8_t mode = snes_frame_wram()[RAM_BG2_MODE];
  if (mode == BG2_MODE_REDRAW || s_bg2_mode_last == BG2_MODE_REDRAW) return true;
  return mode == BG2_MODE_STAGE && !s_stage_streams;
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
static bool s_goo_parked_last;

static bool goo_parked(const uint8_t *r) {
  return playing(r) && r[RAM_STAGE] == STAGE_SPARK_MANDRILL && r[RAM_BG2_MODE] == BG2_MODE_STAGE &&
         ram16(RAM_BG2_CAM_X) == GOO_PARK_X && ram16(RAM_BG2_CAM_Y) == GOO_PARK_Y;
}

static uint32_t frame_now(void) {
  uint8_t v = snes_frame_wram()[RAM_FRAME];
  s_frames += (uint8_t)(v - s_frame_byte);
  s_frame_byte = v;
  return s_frames;
}

/* Tela da arma nova no fim da fase ($D3 = $0A, $D4 >= 4): o jogo monta essa
 * tela de 256 px com o carregador de linhas da fase. As cargas a mais do
 * widescreen gravavam colunas do mapa (vazias) no meio dela: uma faixa preta
 * de 16 px cortava o X (relato do Odin, 16/12/2026). Ali não há margem para
 * carregar (as margens são pretas). */
static bool stage_exit_screen(void) {
  const uint8_t *r = snes_frame_wram();
  return r[RAM_MODE] == 2 && r[RAM_SUBMODE] == 4 && r[RAM_STAGE_STATE] == STAGE_EXIT && r[RAM_STAGE_STEP] >= 4;
}

/* Coluna nova numa borda: x0 é a da tela original; carrega a do widescreen
 * (x0 deslocado de E). As do meio da margem, se ainda faltam, ficam para
 * on_stream_check. */
static bool on_column(SnesHookCpu *c, int side) {
  note_game_load(layer_index());
  if (s_extra <= 0 || stage_exit_screen() || layer_static(layer_index())) return false;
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
  return VRAM_QUEUE_MAX - reserve - (int)ram16(RAM_VRAM_QUEUE);
}

static bool on_column_left(SnesHookCpu *c, void *u) { (void)u; return on_column(c, 0); }
static bool on_column_right(SnesHookCpu *c, void *u) { (void)u; return on_column(c, 1); }

static bool on_column_return(SnesHookCpu *c, void *u) {
  (void)u;
  if (s_col_n > 0) {
    set_ram16(0x0002, s_col_y);
    set_ram16(0x0000, s_col_queue[--s_col_n]);
    snes_hook_jump(c, COLUMN_ENTRY);
    return true;
  }
  if (s_col_return) {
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
  if (s_extra <= 0 || s_col_n > 0 || s_col_return || stage_exit_screen()) return false;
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
  uint16_t cx = ram16(RAM_CAM_X), cy = ram16(RAM_CAM_Y);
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
  uint16_t cam = ram16(RAM_CAM_X);
  int d = s_fill_done[layer][side];
  for (; d < s_tiles + 16 && s_col_n < fit && s_col_n < 16; d += 16)
    s_col_queue[s_col_n++] = side ? (uint16_t)(cam + 256 + d) : (uint16_t)(cam - 16 - d);
  if (d >= s_tiles + 16) {
    s_fill[layer][side] = false;
    s_fill_done[layer][side] = 0;
  } else {
    s_fill_done[layer][side] = d;
  }
  s_col_y = ram16(RAM_CAM_Y);
  set_ram16(0x0002, s_col_y);
  set_ram16(0x0000, s_col_queue[--s_col_n]);
  s_col_return = STREAM_CONTINUE;
  snes_hook_jump(c, COLUMN_ENTRY);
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
  if (s_extra <= 0 || (s_row_seg == 0 && (stage_exit_screen() || layer_static(layer_index())))) return false;
  int layer = layer_index();
  int room = VRAM_QUEUE_MAX - (layer == 0 ? COLUMN_COST + 3 * ROW_COST : 0) - 0x80 - (int)ram16(RAM_VRAM_QUEUE);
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
    snes_hook_jump(c, ROW_ENTRY);
    return true;
  }
  set_ram16(0x0000, s_row_x);
  s_row_seg = 0;
  return false;
}

/* "Objeto na tela?": as rotinas fazem x - câmera + K e comparam com 256 + 2K
 * (CMP #W; BCS fora). O gancho fica no CMP: soma a folga do widescreen dos
 * dois lados, desvia e deixa o carry como o CMP deixaria (algumas voltam com
 * ele para quem chamou). */
typedef struct OnscreenCheck {
  uint32_t cmp;  /* endereço do CMP #W */
  uint16_t width; /* W */
  uint32_t in;   /* depois do BCS */
  uint32_t out;  /* alvo do BCS */
} OnscreenCheck;

static const OnscreenCheck k_onscreen[] = {
    {0x80DDC0, 0x0140, 0x80DDC5, 0x80DDD1}, /* $80DDB4, K = 32: a mais usada */
    {0x82807A, 0x0180, 0x82807F, 0x82808C}, /* $82806E, K = 64 */
    {0x82809B, 0x01C0, 0x8280A0, 0x8280AF}, /* $82808F, K = 96 */
    {0x8280C0, 0x0140, 0x8280C5, 0x8280D4}, /* $8280B4, K = 32 */
    {0x838954, 0x0200, 0x838959, 0x838966}, /* $838948, K = 128 */
    {0x839646, 0x0140, 0x83964B, 0x839658}, /* $83963A, K = 32 */
};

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
  if (obj < ENEMY_FIRST || obj >= ENEMY_END) return false;
  const uint8_t *o = snes_frame_wram() + obj;
  return o[OBJ_ID] == ID_ZERO_SCENE && a >= width && (o[OBJ_COLLISION] & 3) != 0;
}

static bool on_onscreen(SnesHookCpu *c, void *u) {
  const OnscreenCheck *k = (const OnscreenCheck *)u;
  if (s_extra <= 0) return false;
  unsigned v = (unsigned)(snes_hook_a(c) + s_spawn) & 0xFFFF;
  bool out = v >= (unsigned)k->width + 2u * (unsigned)s_spawn ||
             zero_blocked_offscreen(snes_hook_dp(c), snes_hook_a(c), k->width);
  snes_hook_set_carry(c, out);
  snes_hook_jump(c, out ? k->out : k->in);
  return true;
}

static bool add_to_a(SnesHookCpu *c, int delta) {
  if (s_extra > 0) snes_hook_set_a(c, (uint16_t)(snes_hook_a(c) + delta));
  return false;
}

static bool on_spawn_left(SnesHookCpu *c, void *u) { (void)u; return add_to_a(c, -s_spawn); }
static bool on_spawn_right(SnesHookCpu *c, void *u) { (void)u; return add_to_a(c, s_spawn); }
static bool on_spawn_row_x(SnesHookCpu *c, void *u) { (void)u; return add_to_a(c, -s_spawn); }
static bool on_spawn_row_n(SnesHookCpu *c, void *u) { (void)u; return add_to_a(c, 2 * s_spawn / 32); }

/* Gatilhos de câmera (os que fazem a câmera descer ou subir para a seção
 * seguinte): surgem pela lista da fase como os inimigos, S px antes, e se
 * apagam se a caixa deles fica fora de câmera - 64 a câmera + 320. Surgindo
 * em câmera + 256 + S, o gatilho se apagava no mesmo quadro e a câmera não
 * acompanhava o X (fase do Chill Penguin: o X caía para fora da tela e
 * morria, ou subia para fora dela; relato do Odin de 16/12/2026). A janela
 * aceita S a mais de cada lado. No primeiro gancho A vira câmera - 64 - S; o
 * jogo soma $180 a isso, e o segundo põe mais 2S. */
static bool on_cam_trigger_left(SnesHookCpu *c, void *u) { (void)u; return add_to_a(c, -s_spawn); }
static bool on_cam_trigger_right(SnesHookCpu *c, void *u) { (void)u; return add_to_a(c, 2 * s_spawn); }

/* Inimigos que mexem no mapa ao nascer: o primeiro estado ($01 = 0, $02 = 0)
 * chama $84:8000 (troca blocos do mapa da fase na WRAM e no tilemap). O id 3
 * (x 3200 na fase do Spark Mandrill) ergue um pilar do chão para fechar a
 * arena do subchefe atrás do X; surgindo S px antes, ele nascia com o X ainda
 * do lado de fora, e o pilar trancava o X fora da arena (relato do Odin de
 * 18/12/2026, no 4:3 o pilar também barra). Os outros três da lista fazem a
 * mesma chamada no primeiro estado (achados lendo o código de cada id na
 * tabela $80:F8DD). Esses objetos esperam, sem rodar e sem aparecer, até a
 * posição de nascimento entrar na faixa em que o 4:3 os criaria: colunas de
 * câmera - 32 a câmera + 288 e linhas de câmera - 32 a câmera + 272 ($80DC36). */
static const uint8_t k_map_writer_ids[] = {3, 20, 65, 100};

/* O objeto em D (posição de nascimento em +5 e +8) está na faixa em que o
 * surgimento do 4:3 o criaria? */
static bool in_4x3_spawn(unsigned obj) {
  int x = ram16(obj + 5), y = ram16(obj + 8);
  int cx = ram16(RAM_SPAWN_CAM_X), cy = ram16(RAM_SPAWN_CAM_Y);
  return x >= ((cx - 32) & ~31) && x < ((cx + 256) & ~31) + 32 && y >= cy - 32 && y < cy + 272;
}

static bool on_enemy_update(SnesHookCpu *c, void *u) {
  (void)u;
  if (s_extra <= 0) return false;
  unsigned id = snes_hook_x(c) >> 1, obj = snes_hook_dp(c);
  bool writer = false;
  for (size_t i = 0; i < sizeof(k_map_writer_ids); i++) writer |= id == k_map_writer_ids[i];
  if (!writer || obj < ENEMY_FIRST || obj >= ENEMY_END) return false;
  const uint8_t *ram = snes_frame_wram();
  if (ram[obj + 1] != 0 || ram[obj + 2] != 0) return false;
  if (in_4x3_spawn(obj)) return false;
  snes_hook_jump(c, ENEMY_UPDATE_SKIP);
  return true;
}

/* Eventos (fila $1D08) que se apagam ao nascer conforme a posição do X. O id
 * 13 ($88:EBEE, fase do Spark Mandrill, nasce em x 3008, y 640) controla o
 * BG2 perto do poço: com o X entre x $0B00 e $0C20, ele põe o BG2 no modo do
 * subchefe ($1E89 = $0C, $80:E008) quando o X desce para o corredor da arena,
 * e se apaga de vez quando o X passa de $0C20. Com o X à esquerda de $0B00 ele
 * se apaga ($82:8387) e só volta se a coluna ou a linha dele entrar de novo no
 * surgimento. Surgindo S px antes, ele nascia com o X ainda antes de $0B00 e
 * se apagava; o BG2 ficava no modo de fundo (2), o subchefe não se prendia a
 * ele ($84:B3FD) e o ataque em que o x sai da tabela do BG2 ($84:B781) jogava
 * o subchefe ~1400 px para a esquerda: ele sumia sem explodir e a arena não
 * abria (relato do Odin de 19/12/2026). Como os inimigos de cima, esses ids
 * esperam no primeiro estado ($01 = 0) até a faixa do 4:3. Os outros eventos
 * que olham o x do X ao nascer esperam por ele ou usam as checagens de "na
 * tela?" já alargadas (ver docs/context/mmx1-widescreen.md). */
static const uint8_t k_x_gate_event_ids[] = {13};

static bool on_event_update(SnesHookCpu *c, void *u) {
  if (s_extra <= 0) return false;
  unsigned id = snes_hook_x(c) >> 1, obj = snes_hook_dp(c);
  bool gate = false;
  for (size_t i = 0; i < sizeof(k_x_gate_event_ids); i++) gate |= id == k_x_gate_event_ids[i];
  if (!gate || obj < EVENT_FIRST || obj >= EVENT_END) return false;
  if (snes_frame_wram()[obj + 1] != 0 || in_4x3_spawn(obj)) return false;
  snes_hook_jump(c, (uint32_t)(uintptr_t)u);
  return true;
}

/* Eventos de carga de gráficos (fila do tipo 2, id 21 a 23, $83FD7B):
 * disparam quando o X cruza o x do evento, e os inimigos dali em diante
 * recebem a base de tiles ao nascer. Como os inimigos surgem S px antes, o
 * disparo vem S px antes também (S somado à posição do X, nos dois estados
 * do evento: um limiar só, sem disparar de novo no sentido contrário); senão
 * o inimigo nasce sem os gráficos e fica com os tiles de outro (os voadores do
 * começo da fase de introdução). Com a câmera travada (corredor e sala de
 * chefe) nada surge antes e não há o que adiantar: ali o adiantamento
 * carregava os gráficos do chefe por cima dos da porta enquanto ela fechava. */
static bool on_gfx_event(SnesHookCpu *c, void *u) {
  (void)u;
  if (s_extra <= 0 || snes_hook_x(c) != GFX_EVENT_AXIS_X) return false;
  if ((int)ram16(RAM_CAM_MAX_X) - (int)ram16(RAM_CAM_MIN_X) <= LOCK_WINDOW) return false;
  return add_to_a(c, s_spawn);
}

/* Gráficos antes do evento: com o widescreen um inimigo pode nascer (na
 * margem) antes do evento que carrega os gráficos dele, coisa que no 4:3 não
 * acontece porque ali ele só nasceria mais perto. Fica com a base que estiver
 * na tabela (0, ou a de outra fase) e é desenhado com os tiles de outra coisa
 * (relato do Odin, 18/12/2026: a cápsula do braço na fase do Flame Mammoth,
 * vista da beirada, atrás da parede de onde o 4:3 não a alcança). Por isso as
 * cargas são acompanhadas: a primeira do READY (começo da fase ou volta depois
 * da morte) zera a lista, e cada carga marca o grupo com um número de ordem.
 * Um inimigo que nasce com o grupo fora da lista tem as peças da margem
 * descartadas, como no 4:3; quando o grupo carrega, ele recebe a base e a
 * paleta como se nascesse naquela hora. Sem ter visto o READY (boot direto
 * num save state, ou depois de carregar um estado) nada é tocado. */
static bool s_gfx_track;            /* a lista abaixo vale */
static bool s_gfx_load_ready;       /* a carga anterior foi no READY */
static uint32_t s_gfx_serial;       /* cargas desde o READY */
static uint32_t s_gfx_scan_serial;  /* s_gfx_serial na varredura anterior */
static uint32_t s_gfx_group[256];   /* ordem da última carga do grupo (0 = não carregado) */
static uint8_t s_gfx_old_base[256]; /* base e paleta na tabela antes dessa carga */
static uint8_t s_gfx_old_pal[256];
static bool s_draw_hidden;          /* o objeto em desenho não mostra peças na margem */
#define ENEMY_SLOTS ((ENEMY_END - ENEMY_FIRST) / ENEMY_SIZE)
/* Vagas da fila 3 na varredura anterior (id, 0 = vazia). O inimigo nasce às
 * vezes quadros antes de ser desenhado (fora da área dos sprites), então o
 * nascimento é visto na varredura e decidido no primeiro desenho. Um inimigo
 * que já estava ali (a pausa, por exemplo) não é tocado. */
static uint8_t s_slot_id[ENEMY_SLOTS];
static bool s_slot_valid;
static uint8_t s_born[ENEMY_SLOTS];         /* id que nasceu e ainda não foi desenhado */
static uint32_t s_born_serial[ENEMY_SLOTS]; /* cargas antes do quadro do nascimento */
/* id de cada vaga que nasceu sem os gráficos (0 = nenhum) e a base que ela
 * recebeu: só essas são corrigidas, e só se o objeto não trocou a base. */
static uint8_t s_no_gfx[ENEMY_SLOTS];
static uint8_t s_no_gfx_base[ENEMY_SLOTS];

static bool on_gfx_load(SnesHookCpu *c, void *u) {
  (void)u;
  const uint8_t *r = snes_frame_wram();
  bool ready = r[RAM_MODE] == 2 && r[RAM_SUBMODE] == 4 && r[RAM_STAGE_STATE] < RAM_STAGE_STATE_READY;
  if (ready && !s_gfx_load_ready) {
    memset(s_gfx_group, 0, sizeof(s_gfx_group));
    memset(s_born, 0, sizeof(s_born));
    memset(s_no_gfx, 0, sizeof(s_no_gfx));
    s_gfx_serial = s_gfx_scan_serial = 0;
    s_gfx_track = true;
  }
  if (r[RAM_MODE] != 2) s_gfx_track = false; /* demonstração */
  s_gfx_load_ready = ready;
  uint8_t g = (uint8_t)snes_hook_x(c);
  s_gfx_old_base[g] = r[RAM_GFX_BASE + g];
  s_gfx_old_pal[g] = r[RAM_GFX_PALETTE + g];
  s_gfx_group[g] = ++s_gfx_serial;
  return false;
}

/* Uma vez por quadro, depois da lógica: quem ocupa cada vaga. */
static void scan_enemy_slots(const uint8_t *r) {
  for (int n = 0; n < ENEMY_SLOTS; n++) {
    uint16_t obj = (uint16_t)(ENEMY_FIRST + n * ENEMY_SIZE);
    uint8_t id = r[obj] ? r[obj + OBJ_ID] : 0;
    if (id != s_slot_id[n]) {
      s_born[n] = s_slot_valid ? id : 0;
      s_born_serial[n] = s_gfx_scan_serial;
      s_no_gfx[n] = 0;
      s_slot_id[n] = id;
    }
  }
  s_gfx_scan_serial = s_gfx_serial;
  s_slot_valid = true;
}

static void give_gfx(uint8_t *r, uint16_t obj, uint8_t g) {
  r[obj + OBJ_TILE_BASE] = r[RAM_GFX_BASE + g];
  r[obj + OBJ_PALETTE] = r[RAM_GFX_PALETTE + g];
}

static bool boss_room(const uint8_t *ram);

static bool on_draw_object(SnesHookCpu *c, void *u) {
  (void)u;
  s_draw_hidden = false;
  if (s_extra <= 0) return false;
  uint16_t obj = snes_hook_x(c);
  /* Porta da sala do chefe: só a folha de dentro, como no 4:3 (com a folha de
   * fora na margem a porta parecia dobrada, relato do Odin de 18/12/2026); a
   * margem mostra a sala refletida (hud_before_render). */
  if (obj >= RAM_ITEMS && obj < RAM_ITEMS + 16 * 0x30 && (obj - RAM_ITEMS) % 0x30 == 0) {
    const uint8_t *r = snes_frame_wram();
    if (r[obj] && r[obj + 0x0A] == ITEM_DOOR && playing(r) && boss_room(r)) s_draw_hidden = true;
    return false;
  }
  if (!s_gfx_track) return false;
  if (obj < ENEMY_FIRST || obj >= ENEMY_END || (obj - ENEMY_FIRST) % ENEMY_SIZE) return false;
  uint8_t *r = snes_frame_wram();
  int n = (obj - ENEMY_FIRST) / ENEMY_SIZE;
  uint8_t id = r[obj + OBJ_ID];
  if (!r[obj] || !id || (s_no_gfx[n] != id && s_born[n] != id)) return false;
  uint8_t g = snes_hook_read8(c, GFX_GROUP_TABLE + (uint32_t)(id - 1) * 2 + 1);
  if (s_born[n] == id) {
    /* Só quem ainda tem a base e a paleta que o nascimento deu: há inimigos
     * que trocam as duas logo depois (id 45 na fase 8, grupo 75 nunca
     * carregado e paleta própria). */
    s_born[n] = 0;
    uint8_t base = r[obj + OBJ_TILE_BASE], pal = r[obj + OBJ_PALETTE];
    if (!s_gfx_group[g]) {
      if (base == r[RAM_GFX_BASE + g] && pal == r[RAM_GFX_PALETTE + g]) {
        s_no_gfx[n] = id;
        s_no_gfx_base[n] = base;
      }
    } else if (s_gfx_group[g] > s_born_serial[n] && base == s_gfx_old_base[g] && pal == s_gfx_old_pal[g]) {
      give_gfx(r, obj, g); /* carregou no quadro do nascimento ou depois */
    }
  }
  if (s_no_gfx[n] == id) {
    if (!s_gfx_group[g]) {
      s_draw_hidden = true;
    } else {
      if (r[obj + OBJ_TILE_BASE] == s_no_gfx_base[n]) give_gfx(r, obj, g);
      s_no_gfx[n] = 0;
    }
  }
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
  if (s_extra <= 0) return false;
  if (s_draw_hidden) {
    /* Só o que o 4:3 mostraria. */
    snes_hook_jump(c, snes_hook_a(c) < 0x10Fu ? SPRITE_X_YES : SEC_RTS);
    return true;
  }
  unsigned v = (unsigned)(snes_hook_a(c) + s_extra) & 0xFFFF;
  snes_hook_jump(c, v < 0x10Fu + 2u * (unsigned)s_extra ? SPRITE_X_YES : SEC_RTS);
  return true;
}

void mmx1_wide_after_load(void) {
  s_gfx_track = false;
  s_gfx_load_ready = false;
  s_slot_valid = false;
  s_draw_hidden = false;
  s_bg2_mode_last = 0;
  s_goo_parked_last = false;
  memset(s_slot_id, 0, sizeof(s_slot_id));
  memset(s_born, 0, sizeof(s_born));
  memset(s_no_gfx, 0, sizeof(s_no_gfx));
}

void mmx1_wide_reset(void) {
  mmx1_wide_after_load();
  s_extra = s_tiles = s_spawn = 0;
  s_row_seg = 0;
  s_col_n = 0;
  s_col_return = 0;
  memset(s_fill, 0, sizeof(s_fill));
  memset(s_fill_done, 0, sizeof(s_fill_done));
  memset(s_was_static, 0, sizeof(s_was_static));
  s_stage_streams = false;
  memset(s_cam_known, 0, sizeof(s_cam_known));
  s_door[0] = s_door[1] = false;
}

void mmx1_wide_init(void) {
  snes_hooks_add(HOOK_SPRITE_X, on_sprite_x, NULL);
  snes_hooks_add(HOOK_DRAW_OBJECT, on_draw_object, NULL);
  snes_hooks_add(HOOK_DRAW_END, on_draw_end, NULL);
  snes_hooks_add(HOOK_DRAW_FULL, on_draw_end, NULL);
  snes_hooks_add(HOOK_COLUMN_LEFT, on_column_left, NULL);
  snes_hooks_add(HOOK_COLUMN_RIGHT, on_column_right, NULL);
  snes_hooks_add(HOOK_COLUMN_RETURN, on_column_return, NULL);
  snes_hooks_add(HOOK_STREAM_CHECK, on_stream_check, NULL);
  snes_hooks_add(ROW_ENTRY, on_row_entry, NULL);
  snes_hooks_add(HOOK_ROW_RETURN, on_row_return, NULL);
  /* Os inimigos surgem além da margem e as checagens de "na tela?" aceitam a
   * margem: ver "Surgimento" em docs/context/mmx1-widescreen.md. */
  snes_hooks_add(HOOK_SPAWN_LEFT, on_spawn_left, NULL);
  snes_hooks_add(HOOK_SPAWN_RIGHT, on_spawn_right, NULL);
  snes_hooks_add(HOOK_SPAWN_ROW_X, on_spawn_row_x, NULL);
  snes_hooks_add(HOOK_SPAWN_ROW_N, on_spawn_row_n, NULL);
  snes_hooks_add(HOOK_GFX_EVENT, on_gfx_event, NULL);
  snes_hooks_add(HOOK_GFX_LOAD, on_gfx_load, NULL);
  snes_hooks_add(HOOK_CAM_TRIGGER_LEFT, on_cam_trigger_left, NULL);
  snes_hooks_add(HOOK_CAM_TRIGGER_RIGHT, on_cam_trigger_right, NULL);
  snes_hooks_add(HOOK_ENEMY_UPDATE, on_enemy_update, NULL);
  snes_hooks_add(HOOK_EVENT_UPDATE, on_event_update, (void *)(uintptr_t)EVENT_UPDATE_NEXT);
  snes_hooks_add(HOOK_EVENT_UPDATE_PRIO, on_event_update, (void *)(uintptr_t)EVENT_UPDATE_PRIO_NEXT);
  for (size_t i = 0; i < sizeof(k_onscreen) / sizeof(k_onscreen[0]); i++)
    snes_hooks_add(k_onscreen[i].cmp, on_onscreen, (void *)&k_onscreen[i]);
}

void mmx1_wide_set_extra(int extra) {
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
  if (extra > 0) snes_frame_set_render_hooks(SNES_FRAME_HOOK_WIDE, hud_before_render, hud_after_render, NULL);
  else if (s_extra_hooks) snes_frame_set_render_hooks(SNES_FRAME_HOOK_WIDE, NULL, NULL, NULL);
  s_extra_hooks = extra > 0;
}

void mmx1_wide_leave(void) {
  mmx1_wide_set_extra(0);
  mmx1_wide_reset();
}

void mmx1_wide_set_bars(bool on) { s_bars = on; }

/* ---- HUD nas bordas ------------------------------------------------------
 * As barras da HUD são sprites em x fixo (docs/context/mmx1-hud.md): vida em
 * x = 8 (entradas 0-6), arma em x = 24 (7-15), chefe em x = 232 (16-23). Com
 * widescreen elas ficariam no meio da tela larga; entre o NMI e a primeira
 * linha elas vão para as bordas (x - extra / x + extra) e voltam depois da
 * imagem, sem o jogo perceber. A tarja das margens não cobre essas entradas. */

typedef struct Moved {
  int count;
  uint8_t entry[24];
  uint16_t word0[24];
  uint8_t high[24]; /* byte da tabela alta inteiro */
} Moved;

static Moved s_moved;

static bool hud_entry(const uint16_t *oam, int i, int x) {
  if ((oam[i * 2] & 0xFF) != x || (oam[i * 2] >> 8) >= 224) return false;
  if (((oam[i * 2 + 1] >> 8) & 0x31) != 0x30) return false; /* prioridade 3, tabela 0 */
  return true;
}

static void move_range(uint16_t *oam, uint8_t *high, uint8_t *keep, int first, int last, int x, int dx) {
  for (int i = first; i <= last; i++) {
    if (!hud_entry(oam, i, x)) continue;
    /* A tabela alta pode já ter o bit 8 de x ligado (x >= 256): aí não é HUD. */
    int bit = (i & 3) * 2;
    if ((high[i >> 2] >> bit) & 1) continue;
    if (s_moved.count >= 24) return;
    s_moved.entry[s_moved.count] = (uint8_t)i;
    s_moved.word0[s_moved.count] = oam[i * 2];
    s_moved.high[s_moved.count] = high[i >> 2];
    s_moved.count++;
    unsigned nx = (unsigned)(x + dx) & 0x1FF;
    oam[i * 2] = (uint16_t)((oam[i * 2] & 0xFF00) | (nx & 0xFF));
    high[i >> 2] = (uint8_t)((high[i >> 2] & ~(1u << bit)) | ((nx >> 8) << bit));
    keep[i >> 3] |= (uint8_t)(1u << (i & 7));
  }
}

/* Jogando de fato: fora disso (título, telas de texto, menus, senha,
 * seleção, apresentação do chefe, tela de pausa, tela da arma nova no fim da
 * fase) as telas são de 256 pixels. */
static bool playing(const uint8_t *ram) {
  if (stage_exit_screen()) return false;
  /* Só $D2 = 4: depois de um game over a tela de senha vem com $D2 = $0A e
   * mostrava o fundo verde dela nas margens. */
  return ((ram[RAM_MODE] == 2 && ram[RAM_SUBMODE] == 4) || ram[RAM_MODE] == 128) && !ram[RAM_MENU];
}

/* Câmera presa num ponto ou numa janela estreita (trava de cena, como a da
 * abelha na introdução, e quase todas as salas de chefe) ou barra de vida do
 * chefe na tela (a sala do Flame Mammoth tem 368 px: a câmera rola 112).
 * Nessas o mapa continua dos lados em vez da tarja. */
static bool locked_room(const uint8_t *ram) {
  return (int)ram16(RAM_CAM_MAX_X) - (int)ram16(RAM_CAM_MIN_X) <= LOCK_WINDOW ||
         ram[RAM_BOSS_BAR] || ram[RAM_BOSS_BAR + 1];
}

/* Sala do chefe: barra de vida do chefe na tela, ou câmera travada no ponto
 * da sala do chefe da fase (antes da barra aparecer). Outras salas travadas
 * não contam: na queda para a seção de baixo da fase do Armored Armadillo
 * (câmera presa em x 256) o espelho copiava para a margem uma coluna do BG2
 * que no 4:3 fica escondida atrás do BG1 (água azul na margem esquerda,
 * relato do Odin de 16/12/2026). Ali a margem mostra o mapa como é. */
static const uint16_t k_boss_room_x[9] = {
    0xFFFF, 7424, 7936, 5120, 7680, 6656, 7424, 0xFFFF /* Boomer Kuwanger: fase vertical, x sempre 0 */, 7680,
};

static bool boss_room(const uint8_t *ram) {
  if (ram[RAM_BOSS_BAR] || ram[RAM_BOSS_BAR + 1]) return true;
  if (!locked_room(ram)) return false;
  uint8_t stage = ram[RAM_STAGE];
  return stage < 9 && ram16(RAM_CAM_MIN_X) == k_boss_room_x[stage];
}

/* Sala no começo do mapa: o limite esquerdo da câmera fica no começo dele
 * (0, ou 16 nas fases do Launch Octopus e do Flame Mammoth, que escondem a
 * primeira coluna). O que fica antes dele é fora do mapa, e a margem mostra o
 * começo da fase em espelho (pedido do usuário, 18/12/2026). Uma sala que
 * começa mais adiante tem outro trecho do mapa à esquerda: ali fica a tarja. */
#define MAP_START_MAX 64
static bool map_start_room(const uint8_t *ram) {
  int min = ram[RAM_CAM_MIN_X] | (ram[RAM_CAM_MIN_X + 1] << 8);
  int max = ram[RAM_CAM_MAX_X] | (ram[RAM_CAM_MAX_X + 1] << 8);
  return min < MAP_START_MAX && min <= max;
}

/* Fim do mapa à direita, por fase (-1: não conferido). Depois dele o mapa
 * acaba em tiles pretos (não tile 0, e o preenchimento por vazio não pega).
 * Boomer Kuwanger: 7 telas; a sala de fora (limite direito 1536, plataforma
 * vermelha com o céu) mostrava uma tarja à direita (relato do Odin de
 * 18/12/2026). Numa sala cujo limite direito chega ao fim do mapa, a margem
 * direita mostra o fim da fase em espelho, como o começo. */
static const int16_t k_map_end_x[9] = {-1, -1, -1, -1, -1, -1, -1, 1792, -1};
static int map_end_room(const uint8_t *ram) {
  uint8_t stage = ram[RAM_STAGE];
  if (stage >= 9 || k_map_end_x[stage] < 0) return -1;
  return ram16(RAM_CAM_MAX_X) + 256 == k_map_end_x[stage] ? k_map_end_x[stage] : -1;
}

/* Sala estreita: a sala tem a largura da tela (limites iguais, num múltiplo
 * de 256), como o poço vertical da fase do Spark Mandrill em x 2816 (relato
 * do Odin de 18/12/2026: à esquerda um recorte de outro trecho, à direita o
 * corredor seguinte, que parecia uma porta por onde o X não passava). Sala
 * travada não tem tarja (a trava da abelha na introdução mostra o mapa de
 * verdade dos lados; lá a janela é de 30 e 4 px, fora de múltiplos de 256);
 * aqui os lados são outros trechos, e a margem mostra a sala em espelho,
 * como a sala do chefe. Fora: sala do chefe, começo e fim do mapa (na torre
 * do fim do Boomer, x 1536, o lado esquerdo é a mesma torre, cenário de
 * verdade) e o corredor do chefe (porta nas duas beiras, com a tarja de
 * door_bars). */
static bool narrow_room(const uint8_t *ram) {
  int min = ram16(RAM_CAM_MIN_X), max = ram16(RAM_CAM_MAX_X);
  if (min != max || (min & 0xFF) || boss_room(ram) || map_start_room(ram) ||
      map_end_room(ram) >= 0)
    return false;
  bool corridor = s_door[0] && s_door[1] && s_door_room[0] == min && s_door_room[1] == max;
  return !corridor;
}

static void hud_before_render(void *user) {
  (void)user;
  frame_now();
  /* Onde o mapa acaba dentro da margem (sala do chefe), o cenário vizinho
   * continua em espelho em vez do preto. Só nas salas de chefe: numa fase
   * que rola, uma coluna de buraco pode não ter tile no mapa da frente, e lá
   * a tarja já cobre o que passa dos limites. */
  const uint8_t *ram = snes_frame_wram();
  scan_enemy_slots(ram);
  if (ram[RAM_BG2_MODE] != BG2_MODE_STAGE || !playing(ram)) s_stage_streams = false;
  s_bg2_mode_last = ram[RAM_BG2_MODE];
  /* Um quadro a mais depois: o jogo pode já ter mudado a RAM com a PPU ainda
   * na posição antiga ("Sem lentidão"), e o quadro do meio do 120 fps parte
   * dela. */
  {
    bool parked = goo_parked(ram);
    ppu_wide_set_margin_hide(parked || s_goo_parked_last ? 1 << 1 : 0);
    s_goo_parked_last = parked;
  }
  /* Fora da sala do chefe, o preenchimento liga só do lado em que a margem
   * passa do limite da câmera (lá a tarja cobriria): se o BG1 fica vazio
   * desde o limite (o mapa acabou ali, nessa altura), a parede continua em
   * espelho e mmx1_wide_bars não põe a tarja. Relato do Odin de 18/12/2026:
   * Launch Octopus, limite direito 6144, água lisa (BG1 vazio) depois dele. */
  {
    bool boss_fill = playing(ram) && boss_room(ram);
    bool fill_l = boss_fill, fill_r = boss_fill;
    int e = ppu_wide_get_extra(), cam = ram16(RAM_CAM_DRAWN);
    if (playing(ram) && e > 0 && !locked_room(ram)) {
      fill_l = fill_l || (cam - e < (int)ram16(RAM_CAM_MIN_X) && !map_start_room(ram));
      fill_r = fill_r || cam + e > (int)ram16(RAM_CAM_MAX_X);
    }
    ppu_wide_set_fill_sides(fill_l, fill_r);
    /* Fora da sala do chefe, só depois do limite: um buraco do mapa entre a
     * beira da tela e o limite (poço com céu) é mapa de verdade. */
    if (!boss_fill)
      ppu_wide_set_fill_limits((int)ram16(RAM_CAM_MIN_X) - cam, (int)ram16(RAM_CAM_MAX_X) + 256 - cam);
  }
  /* Começo da fase (map_start_room: o começo de cada fase e a do Boomer
   * Kuwanger inteira): antes do limite esquerdo da câmera o BG1 e o BG2
   * continuam em espelho, em vez da tarja. O BG2 começa no x = 0 dele, mas
   * não antes da beira do BG1. O BG2 no modo 12 (mapa fixo que dá a volta,
   * nuvens do Storm Eagle) já cobre a margem e não tem câmera do mapa. A fase
   * do Boomer Kuwanger é vertical, com a câmera presa no começo (sala travada
   * em x 0): à direita da tela de 256 o tilemap tem tiles pretos, e o fim da
   * tela também vira espelho. */
  bool start = playing(ram) && map_start_room(ram);
  int end = start && locked_room(ram) ? ram16(RAM_CAM_MAX_X) + 256 : playing(ram) ? map_end_room(ram) : -1;
  /* Sala do chefe: à esquerda do limite ficam o corredor e a folha de fora
   * da porta de entrada (a porta parecia dobrada, relato do Odin de
   * 18/12/2026). O usuário escolheu a sala refletida ali, a partir do limite
   * esquerdo da câmera (o 4:3 mostra a folha de dentro). A direita continua
   * com o preenchimento (ou o fim do mapa). */
  bool boss = playing(ram) && boss_room(ram);
  bool narrow = playing(ram) && narrow_room(ram);
  if (narrow) end = ram16(RAM_CAM_MAX_X) + 256;
  bool edges = start || end >= 0 || boss || narrow;
  /* Sem começo: ele fica longe, fora da margem (o BG2 não passa da beira do
   * BG1 e acaba no mesmo ponto da tela). */
  const int far = -0x100000;
  int left_x = start || boss || narrow ? ram16(RAM_CAM_MIN_X) : far;
  ppu_wide_set_map_edges(0, edges, ram16(RAM_CAM_DRAWN), left_x, end);
  /* Na sala do chefe o reflexo pula a folha de dentro da porta (16 px), que
   * refletida virava uma segunda folha: a margem mostra a parede da sala. */
  ppu_wide_set_map_edge_skip(0, boss && !start ? DOOR_LEAF : 0, 0);
  ppu_wide_set_map_edges(1, edges && ram[RAM_BG2_MODE] != BG2_MODE_STAGE, ram16(RAM_BG2_CAM_X), start ? 0 : far, -1);
  s_moved.count = 0;
  uint8_t keep[16] = {0};
  int e = ppu_wide_get_extra();
  uint16_t *oam = snes_frame_oam();
  uint8_t *high = snes_frame_high_oam();
  if (e > 0 && s_hud_edge && oam && high) {
    move_range(oam, high, keep, 0, 6, 8, -e);
    move_range(oam, high, keep, 7, 15, 24, -e);
    move_range(oam, high, keep, 16, 23, 232, e);
  }
  ppu_wide_set_keep(keep);
}

static void hud_after_render(void *user) {
  (void)user;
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

void mmx1_wide_set_hud_edge(bool on) { s_hud_edge = on; }

/* Corredor antes do chefe: sala travada com uma porta em cada beira. O 4:3
 * mostra metade de cada porta; além da folha de fora ficam as salas
 * vizinhas, com os gráficos de outro trecho (lixo: céu e mata no corredor do
 * Armored Armadillo, relato do Odin de 16/12/2026). A tarja começa onde o 4:3
 * acaba, no meio de cada porta: só a folha de dentro aparece, como no
 * original (com as duas folhas inteiras, a porta parecia dobrada: "duas
 * portinhas muito feinhas", relato do Odin de 18/12/2026). Com porta só de um lado (sala do chefe, onde a porta de entrada
 * some depois de fechar) não há tarja: a margem não mudaria de repente. */
/* Porta vista em cada beira da sala travada atual e os limites da câmera
 * dessa sala. Entrando pela porta, a de trás só é objeto enquanto fecha
 * (deslocada 16 px para dentro): depois vira cenário e o objeto some
 * (corredor do Chill Penguin, relato do Odin de 17/12/2026; no teste do
 * Armadillo o X renascia dentro do corredor, com as duas portas vivas). Ela
 * vale enquanto os limites forem os mesmos. O meio de cada porta sai dos
 * limites: a porta tem 32 px e a tela de 256 mostra metade dela, então a
 * tarja da esquerda acaba em min e a da direita começa em max + 256. Enquanto
 * a porta fecha (objeto 16 px para dentro), a beira de fora dela é a mesma. */

static void door_bars(const uint8_t *ram, int cam, int e, int *left, int *right) {
  int min = ram16(RAM_CAM_MIN_X), max = ram16(RAM_CAM_MAX_X);
  if (s_door_room[0] != min || s_door_room[1] != max) {
    s_door[0] = s_door[1] = false;
    s_door_room[0] = (uint16_t)min;
    s_door_room[1] = (uint16_t)max;
  }
  /* Com a porta ainda objeto (fechando), a beira de fora vem dela. */
  int l = -1, r = -1;
  for (int i = 0; i < 16; i++) {
    const uint8_t *o = ram + RAM_ITEMS + i * 0x30;
    if (!o[0] || o[0x0A] != ITEM_DOOR) continue;
    int sx = (o[5] | (o[6] << 8)) - cam;
    if (sx - 8 > -e && sx - 8 < 40) {
      s_door[0] = true;
      l = sx - 8 + e;
    } else if (sx + 24 > 216 && sx + 24 < 256 + e) {
      s_door[1] = true;
      r = 256 + e - (sx + 24);
    }
  }
  if (!s_door[0] || !s_door[1]) return;
  int gl = min - (cam - e), gr = (cam + 256 + e) - (max + 256);
  if (gl > l) l = gl;
  if (gr > r) r = gr;
  if (l > *left) *left = l > e ? e : l;
  if (r > *right) *right = r > e ? e : r;
}

void mmx1_wide_bars(int *left, int *right) {
  *left = *right = 0;
  int w, h;
  ppu_wide_image(&w, &h);
  int e = (w - 256) / 2; /* largura do quadro desenhado, não a do próximo */
  if (e <= 0) return;
  /* Fora da fase (título, telas de texto, menus, senha, seleção, apresentação
   * do chefe, tela de pausa) as telas são de 256 pixels: o resto do tilemap só
   * repete ou tem lixo. Margens pretas, como no original. */
  const uint8_t *ram = snes_frame_wram();
  if (!playing(ram)) {
    *left = *right = e;
    return;
  }
  if (!s_bars) return;
  /* A tela mostra o BG1 de cam - e a cam + 256 + e; a câmera do jogo fica entre
   * min e max, então o que passa de min ou de max + 256 o original nunca
   * mostra (portas, salas de chefe, começo e fim da fase). */
  /* A rolagem da PPU tem 10 bits; os bits de cima vêm da câmera do jogo
   * ($00B4, já a do próximo quadro), escolhendo o valor mais perto dela. */
  int game = ram16(RAM_CAM_DRAWN), hs = ppu_wide_frame_scroll(0) & 1023;
  int cam = (game & ~1023) | hs;
  if (cam - game > 512) cam -= 1024;
  else if (game - cam > 512) cam += 1024;
  int min = ram16(RAM_CAM_MIN_X), max = ram16(RAM_CAM_MAX_X);
  if (max < min) return;
  /* No jogo a câmera fica sempre entre os limites ($80E0DE). Fora deles
   * (transições, telas sem fase) os limites não valem para a tela. */
  if (cam < min || cam > max) return;
  /* Sala travada (locked_room): trava de cena, como a da abelha na introdução
   * (os limites se fecham sobre a câmera, ficam iguais e, depois que ela
   * morre, andam com a câmera numa janela de 4 px), e as salas de chefe. O
   * mapa continua dos lados; só o que fica antes do começo do mapa (x < 0) é
   * preto. */
  bool start = map_start_room(ram);
  if (locked_room(ram)) {
    if (!start) *left = cam - e < 0 ? (e - cam > e ? e : e - cam) : 0;
    door_bars(ram, cam, e, left, right);
    return;
  }
  /* No começo da fase (map_start_room) a margem antes do limite esquerdo é o
   * começo do mapa em espelho (hud_before_render), sem tarja; no fim do mapa
   * (map_end_room), a da direita. */
  int l = start ? 0 : min - (cam - e), r = map_end_room(ram) >= 0 ? 0 : cam + e - max;
  {
    /* BG1 vazio desde o limite: a margem é o espelho da parede
     * (hud_before_render liga o preenchimento desse lado), sem tarja. */
    int fl, fr;
    ppu_wide_fill_edges(0, &fl, &fr);
    if (r > 0 && fr <= max + 256 - cam + 8) r = 0;
    if (l > 0 && fl >= min - cam - 8) l = 0;
  }
  *left = l < 0 ? 0 : l > e ? e : l;
  *right = r < 0 ? 0 : r > e ? e : r;
}

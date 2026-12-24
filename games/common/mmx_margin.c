/* O que as margens do widescreen mostram: ver mmx_margin.h.
 *
 * Os endereços citados nos comentários são os do X1, onde cada caso foi visto;
 * o X2 tem as mesmas rotinas em outros endereços
 * (docs/context/mmx2-motor.md, "Widescreen"). */
#include "mmx_margin.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "ppu_wide.h"
#include "snes_frame.h"

#define MODE_GAME 2          /* da seleção de fases em diante (0 título, 128 demonstração no X1) */
#define SUBMODE_STAGE 4      /* 0 seleção, 2 apresentação do chefe, 4 jogando */
#define STATE_PLAYING 4      /* estado da fase: 0 e 2 READY, 4 jogando, 6 morte, 8 chefe vencido, $0A saída */
#define STATE_EXIT 0x0A
#define STEP_WEAPON 4        /* passo da saída: 2 teletransporte, 4 escurecimento e tela da arma nova */
#define LOCK_WINDOW 64       /* limites até 64 px um do outro: trava de cena */
#define ITEM_SIZE 0x30
#define ITEM_COUNT 16
#define DOOR_LEAF 16         /* uma folha da porta (a porta tem duas, de x - 8 a x + 24) */
#define ENEMY_SIZE 0x40
#define ENEMY_SLOTS 15
#define EVENT_COUNT 16
#define EVENT_SIZE 0x10
#define OBJ_ID 0x0A
#define OBJ_LIST_ENTRY 0x0C /* endereço da entrada na lista da fase; 0 se outro objeto o criou */
#define OBJ_PALETTE 0x11
#define OBJ_TILE_BASE 0x18
#define RAM_GFX_BASE 0x18200    /* $7F8200: base de tiles de cada grupo de gráficos */
#define RAM_GFX_PALETTE 0x18300 /* $7F8300 */
#define GFX_EVENT_AXIS_X 5      /* X = 5: compara o x do X com +$05 do evento; 8 seria o y */

static const MmxMarginGame *s_g;
static MmxWideGame s_wide;
static bool s_bars = true;
static bool s_hud_edge = true;
static bool s_door[2];          /* porta vista em cada beira da sala travada (door_bars) */
static uint16_t s_door_room[2]; /* limites da câmera dessa sala */

static uint16_t ram16(unsigned addr) {
  const uint8_t *r = snes_frame_wram();
  return (uint16_t)(r[addr] | (r[addr + 1] << 8));
}

static bool listed(const uint8_t *ids, unsigned id) {
  for (; ids && *ids; ids++)
    if (*ids == id) return true;
  return false;
}

/* Vaga do inimigo nesse endereço; -1 se não for um. */
static int enemy_slot(unsigned obj) {
  unsigned n = obj - s_g->ram_enemies;
  return obj >= s_g->ram_enemies && n < ENEMY_SLOTS * ENEMY_SIZE && n % ENEMY_SIZE == 0 ? (int)(n / ENEMY_SIZE) : -1;
}

/* ---- BG2 sem cargas a mais ---- */

/* Modo da câmera do BG2 ($1E89, índice da tabela $80DF08; rotina em
 * $80DEDB). No 12 a rotina é só um RTS: a fase move o BG2 por conta própria
 * (as nuvens da fase do Storm Eagle) e ele é um mapa fixo, posto inteiro de
 * uma vez; o jogo nunca carrega colunas nem linhas do mapa da fase nele. As
 * cargas a mais do widescreen gravavam ali pedaços de outra parte do mapa
 * (pista, grama, escuro), que ondulavam com as nuvens no meio da tela (relato
 * do Odin, 17/12/2026). Nesse modo o widescreen não carrega nada no BG2: o
 * mapa fixo dá a volta e já cobre as margens. */
#define BG2_MODE_STAGE 12

/* Nem todo modo 12 é mapa fixo: na fase do Launch Octopus (navio da
 * superfície) o jogo carrega o BG2 pelos carregadores de colunas e linhas de
 * sempre (entradas $81 e $80 da fila da VRAM em $5800-$5FFF). Sem as cargas a
 * mais o navio acabava num corte reto na margem direita, e lá embaixo, na
 * máquina do fim da fase, a margem guardava pedaços velhos do navio (o
 * "barco todo quebrado" do relato do Odin, 18/12/2026). Fica fixo só enquanto
 * o jogo não carregou nada no BG2 desde que entrou no modo 12. */
static bool s_stage_streams; /* o jogo carregou coluna ou linha no BG2 neste modo 12 */

/* Só jogando: a apresentação do chefe também usa o modo 12 e carrega o BG2, e
 * no READY da introdução do X2 o jogo põe o mapa fixo (o deserto) pelo
 * carregador de colunas; as cargas a mais gravavam nele uma faixa escura de
 * 96 px, a parte do mapa que vem depois do deserto. A marca se apaga a cada quadro fora do modo 12 ou fora da fase
 * (margin_before_render). */
static void note_game_load(int layer) {
  const uint8_t *r = snes_frame_wram();
  bool ready = r[s_g->ram_mode] == MODE_GAME && r[s_g->ram_mode + 2] < STATE_PLAYING;
  if (layer == 1 && r[s_g->ram_bg2_mode] == BG2_MODE_STAGE && s_g->playing(r) && !ready) s_stage_streams = true;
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
 * redesenho (s_bg2_mode_last, atualizado em margin_before_render). */
#define BG2_MODE_REDRAW 6
static uint8_t s_bg2_mode_last; /* o modo no fim do quadro anterior */
static bool s_bg2_hidden_last;  /* hide_bg2_margin no quadro anterior */

/* BG2 com mapa de 256 px de largura: no fim do X3 o jogo troca o mapa de
 * 512 px por um desses. O widescreen não carrega nada nele, porque não há
 * onde guardar as margens: as colunas a mais davam a volta e apagavam o que o
 * jogo pôs ali (visto em 24/12/2026). São dois casos:
 * - 256 x 256 ($2108 = $58, $05:9A6C): o tronco do Kaiser Sigma. A margem não
 *   mostra o plano (bg2_figure), que ali seria uma segunda cópia do tronco;
 * - 256 x 512 ($5A, evento 32, $39:C0ED): a lava que sobe na fuga, de uma beira
 *   à outra. A repetição do mapa continua a lava na margem. */
static bool bg2_narrow(void) { return snes_frame_bg_width(1) == 256; }
static bool bg2_figure(void) { return bg2_narrow() && snes_frame_bg_height(1) == 256; }

static bool layer_static(int layer) {
  if (layer != 1) return false;
  if (bg2_narrow()) return true;
  uint8_t mode = snes_frame_wram()[s_g->ram_bg2_mode];
  if (mode == BG2_MODE_REDRAW || s_bg2_mode_last == BG2_MODE_REDRAW) return true;
  return mode == BG2_MODE_STAGE && !s_stage_streams;
}

/* Tela da arma nova no fim da fase ($D3 = $0A, $D4 >= 4): o jogo monta essa
 * tela de 256 px com o carregador de linhas da fase. As cargas a mais do
 * widescreen gravavam colunas do mapa (vazias) no meio dela: uma faixa preta
 * de 16 px cortava o X (relato do Odin, 16/12/2026). Ali não há margem para
 * carregar (as margens são pretas). */
bool mmx_margin_stage_exit(void) {
  const uint8_t *r = snes_frame_wram() + s_g->ram_mode;
  return r[0] == MODE_GAME && r[1] == SUBMODE_STAGE && r[2] == STATE_EXIT && r[3] >= STEP_WEAPON;
}

/* O passo STEP_WEAPON começa com a sala do chefe ainda na tela, escurecendo em
 * uns 30 quadros. A imagem só passa a ser a de 256 px depois de apagar: até lá
 * as margens escurecem junto, em vez de sumir de uma vez. */
static bool s_exit_dark = true;
bool mmx_margin_weapon_screen(void) { return mmx_margin_stage_exit() && s_exit_dark; }

/* ---- objetos que esperam a faixa do 4:3 ---- */

/* Inimigos que mexem no mapa ou na câmera ao nascer: o primeiro estado ($01 = 0, $02 = 0)
 * chama $84:8000 (troca blocos do mapa da fase na WRAM e no tilemap). O id 3
 * (x 3200 na fase do Spark Mandrill) ergue um pilar do chão para fechar a
 * arena do subchefe atrás do X; surgindo S px antes, ele nascia com o X ainda
 * do lado de fora, e o pilar trancava o X fora da arena (relato do Odin de
 * 18/12/2026, no 4:3 o pilar também barra). Os outros da lista do
 * jogo fazem a mesma chamada no primeiro estado (achados lendo o código de
 * cada id na tabela $80:F8DD). No X2 a lista tem os subchefes que travam a
 * câmera ao nascer, sem conferir onde o X está: com a margem, recomeçar a fase
 * da Magna Centipede depois do subchefe o fazia nascer 128 px para trás do X, e
 * ele puxava a câmera e o X de volta para a sala dele. Esses objetos esperam, sem rodar e sem aparecer, até a
 * posição de nascimento entrar na faixa em que o 4:3 os criaria: colunas de
 * câmera - 32 a câmera + 288 e linhas de câmera - 32 a câmera + 272 ($80DC36). */

/* O objeto em D (posição de nascimento em +5 e +8) está na faixa em que o
 * surgimento do 4:3 o criaria? */
static bool in_4x3_spawn(unsigned obj) {
  int x = ram16(obj + 5), y = ram16(obj + 8);
  int cx = ram16(s_g->ram_spawn_cam_x), cy = ram16(s_g->ram_spawn_cam_y);
  return x >= ((cx - 32) & ~31) && x < ((cx + 256) & ~31) + 32 && y >= cy - 32 && y < cy + 272;
}

/* Esperando, o objeto não roda a checagem de "na tela?" dele: quando a câmera
 * se afasta, a vaga é devolvida aqui, com a folga da checagem do jogo. */
static bool near_wide_screen(unsigned obj) {
  int x = ram16(obj + 5) - ram16(s_g->ram_spawn_cam_x), y = ram16(obj + 8) - ram16(s_g->ram_spawn_cam_y);
  int s = mmx_wide_spawn() + 64;
  return x >= -s && x < 256 + s && y >= -96 && y < 336;
}

/* O que o jogo faz com quem sai da tela ($82:8387): a posição volta à lista da
 * fase e a vaga fica livre. */
static void free_object(uint8_t *ram, unsigned obj) {
  unsigned entry = ram16(obj + OBJ_LIST_ENTRY);
  if (entry) ram[entry] = ram[entry + 1] = 0;
  memset(ram + obj, 0, 4);
  ram[obj + 0x0E] = ram[obj + 0x0F] = 0;
}

static bool on_enemy_update(SnesHookCpu *c, void *u) {
  (void)u;
  if (mmx_wide_extra() <= 0) return false;
  unsigned id = snes_hook_x(c) >> 1, obj = snes_hook_dp(c);
  if (!listed(s_g->held_enemy_ids, id) || enemy_slot(obj) < 0) return false;
  uint8_t *ram = snes_frame_wram();
  if (ram[obj + 1] != 0 || ram[obj + 2] != 0) return false;
  /* Só quem veio da lista da fase espera. As partes que um chefe cria com o
   * mesmo id nascem na posição 0,0 e a acertam no primeiro estado: contavam
   * como longe da tela e eram apagadas (o robô do Bit e do Byte, id 69, não
   * se montava e a luta não começava; visto em 24/12/2026). */
  if (ram16(obj + OBJ_LIST_ENTRY) == 0) return false;
  if (in_4x3_spawn(obj)) return false;
  if (!near_wide_screen(obj)) free_object(ram, obj);
  snes_hook_jump(c, s_g->enemy_update_skip);
  return true;
}

/* Ao abrir, a porta apaga a fila de inimigos ($04:D394 no X3) sem devolver as
 * posições à lista da fase. No 4:3 os da sala seguinte ainda não nasceram; com
 * a margem já estavam ali, e sumiam de vez: nas fases da Crush Crawfish e da
 * Tunnel Rhino o chefe fica 32 px depois da porta e nunca aparecia. Quem está
 * além da faixa em que o 4:3 o criaria fica: à direita (as portas levam para a
 * direita), ou de qualquer lado se ainda não rodou. */
static bool on_clear_enemies(SnesHookCpu *c, void *u) {
  (void)u;
  if (mmx_wide_extra() <= 0) return false;
  uint8_t *ram = snes_frame_wram();
  int right = ((ram16(s_g->ram_spawn_cam_x) + 256) & ~31) + 32;
  for (int n = 0; n < ENEMY_SLOTS; n++) {
    unsigned obj = s_g->ram_enemies + (unsigned)n * ENEMY_SIZE;
    bool waiting = ram[obj + 1] == 0 && ram[obj + 2] == 0;
    if (ram[obj] && !in_4x3_spawn(obj) && (waiting || ram16(obj + 5) >= right)) continue;
    memset(ram + obj, 0, 4);
    ram[obj + 0x27] = ram[obj + 0x28] = 0;
    ram[obj + 0x0E] = ram[obj + 0x0F] = 0;
  }
  snes_hook_jump(c, s_g->clear_enemies_done);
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
static bool on_event_update(SnesHookCpu *c, void *u) {
  if (mmx_wide_extra() <= 0) return false;
  unsigned id = snes_hook_x(c) >> 1, obj = snes_hook_dp(c);
  if (!listed(s_g->gated_event_ids, id)) return false;
  if (obj < s_g->ram_events || obj >= (unsigned)s_g->ram_events + EVENT_COUNT * EVENT_SIZE) return false;
  if (snes_frame_wram()[obj + 1] != 0 || in_4x3_spawn(obj)) return false;
  snes_hook_jump(c, *(const uint32_t *)u);
  return true;
}

/* ---- gráficos dos inimigos ---- */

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
  if (mmx_wide_extra() <= 0 || snes_hook_x(c) != GFX_EVENT_AXIS_X) return false;
  if ((int)ram16(s_g->ram_cam_max_x) - (int)ram16(s_g->ram_cam_min_x) <= LOCK_WINDOW) return false;
  return mmx_wide_add_to_a(c, mmx_wide_spawn());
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
  const uint8_t *m = r + s_g->ram_mode;
  bool ready = m[0] == MODE_GAME && m[1] == SUBMODE_STAGE && m[2] < STATE_PLAYING;
  if (ready && !s_gfx_load_ready) {
    memset(s_gfx_group, 0, sizeof(s_gfx_group));
    memset(s_born, 0, sizeof(s_born));
    memset(s_no_gfx, 0, sizeof(s_no_gfx));
    s_gfx_serial = s_gfx_scan_serial = 0;
    s_gfx_track = true;
  }
  if (m[0] != MODE_GAME) s_gfx_track = false; /* demonstração */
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
    unsigned obj = s_g->ram_enemies + (unsigned)n * ENEMY_SIZE;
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

static void give_gfx(uint8_t *r, unsigned obj, uint8_t g) {
  r[obj + OBJ_TILE_BASE] = r[RAM_GFX_BASE + g];
  r[obj + OBJ_PALETTE] = r[RAM_GFX_PALETTE + g];
}

static bool boss_room(const uint8_t *ram);

bool mmx_margin_hides(SnesHookCpu *c, unsigned obj) {
  if (mmx_wide_extra() <= 0) return false;
  /* Porta da sala do chefe: só a folha de dentro, como no 4:3 (com a folha de
   * fora na margem a porta parecia dobrada, relato do Odin de 18/12/2026); a
   * margem mostra a sala refletida (margin_before_render). */
  if (obj >= s_g->ram_items && obj < (unsigned)s_g->ram_items + ITEM_COUNT * ITEM_SIZE && (obj - s_g->ram_items) % ITEM_SIZE == 0) {
    const uint8_t *r = snes_frame_wram();
    return r[obj] && r[obj + OBJ_ID] == s_g->item_door && s_g->playing(r) && boss_room(r);
  }
  int n = enemy_slot(obj);
  if (!s_gfx_track || n < 0) return false;
  uint8_t *r = snes_frame_wram();
  uint8_t id = r[obj + OBJ_ID];
  if (!r[obj] || !id || (s_no_gfx[n] != id && s_born[n] != id)) return false;
  uint8_t g = snes_hook_read8(c, s_g->gfx_group_table + (uint32_t)(id - 1) * (uint32_t)s_g->gfx_group_stride);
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
    if (!s_gfx_group[g]) return true;
    if (r[obj + OBJ_TILE_BASE] == s_no_gfx_base[n]) give_gfx(r, obj, g);
    s_no_gfx[n] = 0;
  }
  return false;
}

void mmx_margin_after_load(void) {
  s_gfx_track = false;
  s_gfx_load_ready = false;
  s_slot_valid = false;
  s_bg2_mode_last = 0;
  s_bg2_hidden_last = false;
  s_exit_dark = true;
  memset(s_slot_id, 0, sizeof(s_slot_id));
  memset(s_born, 0, sizeof(s_born));
  memset(s_no_gfx, 0, sizeof(s_no_gfx));
}

void mmx_margin_reset(void) {
  mmx_margin_after_load();
  mmx_wide_reset();
  s_stage_streams = false;
  s_door[0] = s_door[1] = false;
}

/* ---- HUD nas bordas ------------------------------------------------------
 * As barras da HUD são sprites em x fixo (docs/context/mmx1-hud.md): vida em
 * x = 8 (entradas 0-6), arma em x = 24 (7-15), chefe em x = 232 (16-23). Com
 * widescreen elas ficariam no meio da tela larga; entre o NMI e a primeira
 * linha elas vão para as bordas (x - extra / x + extra) e voltam depois da
 * imagem, sem o jogo perceber. A tarja das margens não cobre essas entradas. */

/* Câmera presa num ponto ou numa janela estreita (trava de cena, como a da
 * abelha na introdução, e quase todas as salas de chefe) ou barra de vida do
 * chefe na tela (a sala do Flame Mammoth tem 368 px: a câmera rola 112).
 * Nessas o mapa continua dos lados em vez da tarja. Na revanche do Blizzard
 * Buffalo, no X3, a sala tem duas telas e o X já começa nela: conta desde o
 * READY, senão a tarja virava espelho quando a barra aparecia. */
static bool locked_room(const uint8_t *ram) {
  uint8_t stage = ram[s_g->ram_stage];
  int min = ram16(s_g->ram_cam_min_x), max = ram16(s_g->ram_cam_max_x);
  bool wide_boss = stage < s_g->stage_count && s_g->boss_room_x[stage] != 0xFFFF && min == s_g->boss_room_x[stage] &&
                   max - min <= 256;
  return max - min <= LOCK_WINDOW || wide_boss || ram[s_g->ram_boss_bar] || ram[s_g->ram_boss_bar + 1];
}

/* Sala de uma tela com chefe que não é a do chefe da fase (mirror_boss_rooms, no
 * X2: X-Hunters, revanche, Zero e Sigma). Vale como sala estreita, com o
 * espelho dos dois lados, e não muda quando a barra do chefe aparece: à direita
 * ficam a sala do chefe vizinho ou meia porta. */
static bool side_boss_room(const uint8_t *ram) {
  if (!s_g->mirror_boss_rooms) return false;
  int min = ram16(s_g->ram_cam_min_x);
  uint8_t stage = ram[s_g->ram_stage];
  if ((min & 0xFF) || min != ram16(s_g->ram_cam_max_x)) return false;
  return stage >= s_g->stage_count || min != s_g->boss_room_x[stage];
}

/* Sala do chefe: barra de vida do chefe na tela, ou câmera travada no ponto
 * da sala do chefe da fase (antes da barra aparecer). Outras salas travadas
 * não contam: na queda para a seção de baixo da fase do Armored Armadillo
 * (câmera presa em x 256) o espelho copiava para a margem uma coluna do BG2
 * que no 4:3 fica escondida atrás do BG1 (água azul na margem esquerda,
 * relato do Odin de 16/12/2026). Ali a margem mostra o mapa como é. */
static bool boss_room(const uint8_t *ram) {
  if (side_boss_room(ram)) return false;
  if (ram[s_g->ram_boss_bar] || ram[s_g->ram_boss_bar + 1]) return true;
  if (!locked_room(ram)) return false;
  uint8_t stage = ram[s_g->ram_stage];
  return stage < s_g->stage_count && s_g->boss_room_x[stage] != 0xFFFF &&
         ram16(s_g->ram_cam_min_x) == s_g->boss_room_x[stage];
}

/* Sala no começo do mapa: o limite esquerdo da câmera fica no começo dele
 * (0, ou 16 nas fases do Launch Octopus e do Flame Mammoth, que escondem a
 * primeira coluna). O que fica antes dele é fora do mapa, e a margem mostra o
 * começo da fase em espelho (pedido do usuário, 18/12/2026). Uma sala que
 * começa mais adiante tem outro trecho do mapa à esquerda: ali fica a tarja. */
#define MAP_START_MAX 64
static bool map_start_room(const uint8_t *ram) {
  int min = ram[s_g->ram_cam_min_x] | (ram[s_g->ram_cam_min_x + 1] << 8);
  int max = ram[s_g->ram_cam_max_x] | (ram[s_g->ram_cam_max_x + 1] << 8);
  return min >= s_g->map_start_x && min < s_g->map_start_x + MAP_START_MAX && min <= max;
}

/* Câmera do BG2 no começo do mapa da fase. */
static int bg2_start(const uint8_t *ram) {
  uint8_t stage = ram[s_g->ram_stage];
  return s_g->bg2_start_x && stage < s_g->stage_count ? s_g->bg2_start_x[stage] : 0;
}

/* Beiras do mapa do BG2 (bg2_layout). No X3 ele tem só as telas que o 4:3
 * alcança: na Crush Crawfish o céu acaba em x 1024, bem onde a câmera do BG2
 * para, e no telhado da introdução a cidade acaba em 3840; a margem passava
 * dali e mostrava uma faixa preta (ou o que estivesse atrás). A beira vale onde
 * a tela seguinte é vazia (os 256 blocos iguais) e a de dentro não, em cada uma
 * das duas linhas de telas visíveis. */
static bool bg2_screen_blank(const uint8_t *ram, int sx, int sy) {
  if (sx < 0 || sx > 31) return true;
  unsigned at = s_g->bg2_screens + 512u * ram[s_g->bg2_layout + 32 * (sy & 31) + sx];
  if (at + 512 > 0x20000) return true; /* mapa sendo trocado */
  return memcmp(ram + at, ram + at + 2, 510) == 0;
}

static bool bg2_map_ends(const uint8_t *ram, int in, int out, int sy) {
  return bg2_screen_blank(ram, out, sy) && !bg2_screen_blank(ram, in, sy);
}

/* Fim do mapa à direita, por fase (-1: não conferido). Depois dele o mapa
 * acaba em tiles pretos (não tile 0, e o preenchimento por vazio não pega).
 * Boomer Kuwanger: 7 telas; a sala de fora (limite direito 1536, plataforma
 * vermelha com o céu) mostrava uma tarja à direita (relato do Odin de
 * 18/12/2026). Numa sala cujo limite direito chega ao fim do mapa, a margem
 * direita mostra o fim da fase em espelho, como o começo. */
static int map_end_room(const uint8_t *ram) {
  uint8_t stage = ram[s_g->ram_stage];
  if (stage >= s_g->stage_count || s_g->map_end_x[stage] < 0) return -1;
  return ram16(s_g->ram_cam_max_x) + 256 == s_g->map_end_x[stage] ? s_g->map_end_x[stage] : -1;
}

/* Sala da lista door_room_x: tem porta e chefe (ou subchefe). */
static bool listed_door_room(const uint8_t *ram) {
  uint8_t stage = ram[s_g->ram_stage];
  if (!s_g->door_room_x || stage >= s_g->stage_count) return false;
  for (int i = 0; i < s_g->door_rooms; i++)
    if (ram16(s_g->ram_cam_min_x) == s_g->door_room_x[stage * s_g->door_rooms + i]) return true;
  return false;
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
 * door_bars). Uma sala listada em door_room_x não é corredor: a do Vile, no
 * X3, tem a porta de chefe dos dois lados. Numa delas, a da Blast Hornet, o
 * subchefe deixa o limite direito 2 px antes do esquerdo: continua estreita. */
#define ROOM_CROSS 4
static bool narrow_room(const uint8_t *ram) {
  int min = ram16(s_g->ram_cam_min_x), max = ram16(s_g->ram_cam_max_x);
  if (max < min && min - max <= ROOM_CROSS && listed_door_room(ram)) max = min;
  if (min != max || (min & 0xFF) || boss_room(ram) || map_start_room(ram) ||
      map_end_room(ram) >= 0)
    return false;
  bool corridor = s_door[0] && s_door[1] && s_door_room[0] == min && s_door_room[1] == max;
  return !corridor || listed_door_room(ram);
}

/* Sala listada em door_room_x maior que a tela (a segunda do laboratório do X3
 * antes do chefe, em x 4352, que trava a câmera na queda e depois rola): só a
 * parede da esquerda vira espelho, desde a trava. À esquerda dela ficam a sala
 * de cima e o BG2 cru. */
static bool left_wall_room(const uint8_t *ram) {
  return listed_door_room(ram) && ram16(s_g->ram_cam_max_x) > ram16(s_g->ram_cam_min_x);
}

#define WALL_STRIP 16
#define RAM_DRAWN_Y 2 /* a câmera Y do BG1 vem logo depois da X */
static bool side_walls(const uint8_t *ram, MmxMarginWalls *w) { return s_g->side_walls && s_g->side_walls(ram, w); }

/* Passando pela porta para a sala do chefe: os limites se fecham até a sala, e
 * no fim da rolagem ela já conta como travada (menos de LOCK_WINDOW) sem ser
 * ainda a sala do chefe. Sem isso o que vem depois da parede (o BG2 cru)
 * aparecia na margem direita por uns 20 quadros, até a câmera parar. */
static bool entering_boss_room(const uint8_t *ram) {
  uint8_t stage = ram[s_g->ram_stage];
  int max = ram16(s_g->ram_cam_max_x);
  return stage < s_g->stage_count && s_g->boss_room_x[stage] != 0xFFFF && max == s_g->boss_room_x[stage] &&
         ram16(s_g->ram_cam_min_x) < max;
}

static void margin_before_render(void *user) {
  (void)user;
  mmx_wide_frame();
  if (!mmx_margin_stage_exit()) s_exit_dark = false;
  else if (snes_frame_brightness() == 0) s_exit_dark = true;
  /* Onde o mapa acaba dentro da margem (sala do chefe), o cenário vizinho
   * continua em espelho em vez do preto. Só nas salas de chefe: numa fase
   * que rola, uma coluna de buraco pode não ter tile no mapa da frente, e lá
   * a tarja já cobre o que passa dos limites. */
  const uint8_t *ram = snes_frame_wram();
  scan_enemy_slots(ram);
  if (s_g->before_render) s_g->before_render(ram);
  if (ram[s_g->ram_bg2_mode] != BG2_MODE_STAGE || !s_g->playing(ram)) s_stage_streams = false;
  s_bg2_mode_last = ram[s_g->ram_bg2_mode];
  /* Um quadro a mais depois: o jogo pode já ter mudado a RAM com a PPU ainda
   * na posição antiga ("Sem lentidão"), e o quadro do meio do 120 fps parte
   * dela. */
  {
    bool parked = (s_g->hide_bg2_margin && s_g->hide_bg2_margin(ram)) || (s_g->playing(ram) && bg2_figure());
    ppu_wide_set_margin_hide(parked || s_bg2_hidden_last ? 1 << 1 : 0);
    s_bg2_hidden_last = parked;
    int x0 = 0, x1 = 0;
    if (!s_g->bg2_margin_range || !s_g->playing(ram) || !s_g->bg2_margin_range(ram, &x0, &x1)) x0 = x1 = 0;
    ppu_wide_set_margin_range(1, x0, x1);
  }
  /* Fora da sala do chefe, o preenchimento liga só do lado em que a margem
   * passa do limite da câmera (lá a tarja cobriria): se o BG1 fica vazio
   * desde o limite (o mapa acabou ali, nessa altura), a parede continua em
   * espelho e mmx_margin_bars não põe a tarja. Relato do Odin de 18/12/2026:
   * Launch Octopus, limite direito 6144, água lisa (BG1 vazio) depois dele. */
  {
    bool boss_fill = s_g->playing(ram) && boss_room(ram);
    bool fill_l = boss_fill, fill_r = boss_fill;
    int e = ppu_wide_get_extra(), cam = ram16(s_g->ram_cam_drawn);
    if (s_g->playing(ram) && e > 0 && !locked_room(ram)) {
      fill_l = fill_l || (cam - e < (int)ram16(s_g->ram_cam_min_x) && !map_start_room(ram));
      fill_r = fill_r || cam + e > (int)ram16(s_g->ram_cam_max_x);
    } else if (s_g->playing(ram) && e > 0 && !boss_fill && entering_boss_room(ram)) {
      fill_r = cam + e > (int)ram16(s_g->ram_cam_max_x);
    }
    ppu_wide_set_fill_sides(fill_l, fill_r);
    /* Fora da sala do chefe, só depois do limite: um buraco do mapa entre a
     * beira da tela e o limite (poço com céu) é mapa de verdade. */
    if (!boss_fill)
      ppu_wide_set_fill_limits((int)ram16(s_g->ram_cam_min_x) - cam, (int)ram16(s_g->ram_cam_max_x) + 256 - cam);
  }
  /* Começo da fase (map_start_room: o começo de cada fase e a do Boomer
   * Kuwanger inteira): antes do limite esquerdo da câmera o BG1 e o BG2
   * continuam em espelho, em vez da tarja. O BG2 começa no x = 0 dele, mas
   * não antes da beira do BG1. O BG2 no modo 12 (mapa fixo que dá a volta,
   * nuvens do Storm Eagle) já cobre a margem e não tem câmera do mapa. A fase
   * do Boomer Kuwanger é vertical, com a câmera presa no começo (sala travada
   * em x 0): à direita da tela de 256 o tilemap tem tiles pretos, e o fim da
   * tela também vira espelho. */
  bool start = s_g->playing(ram) && map_start_room(ram);
  int end = start && locked_room(ram) ? ram16(s_g->ram_cam_max_x) + 256 : s_g->playing(ram) ? map_end_room(ram) : -1;
  /* Sala do chefe: à esquerda do limite ficam o corredor e a folha de fora
   * da porta de entrada (a porta parecia dobrada, relato do Odin de
   * 18/12/2026). O usuário escolheu a sala refletida ali, a partir do limite
   * esquerdo da câmera (o 4:3 mostra a folha de dentro). A direita continua
   * com o preenchimento (ou o fim do mapa). */
  bool boss = s_g->playing(ram) && boss_room(ram);
  MmxMarginWalls walls = {0};
  bool walled = s_g->playing(ram) && side_walls(ram, &walls);
  bool narrow = s_g->playing(ram) && !walled && narrow_room(ram);
  bool left_wall = s_g->playing(ram) && !walled && !narrow && left_wall_room(ram);
  if (narrow) end = ram16(s_g->ram_cam_min_x) + 256;
  bool edges = start || end >= 0 || boss || narrow || left_wall || walled;
  /* Sem começo: ele fica longe, fora da margem (o BG2 não passa da beira do
   * BG1 e acaba no mesmo ponto da tela). */
  const int far = -0x100000;
  int left_x = start || boss || narrow || left_wall ? ram16(s_g->ram_cam_min_x) : far;
  ppu_wide_set_map_edge_period(0, walled ? WALL_STRIP : 0);
  if (walled) {
    int below = (int)ram16(s_g->ram_cam_drawn + RAM_DRAWN_Y) >= walls.y;
    left_x = walls.left[below] == MMX_NO_WALL ? far : walls.left[below];
    end = walls.right[below];
    ppu_wide_set_map_edge_split(0, below ? -1 : walls.y & 0x3FF, walls.left[1] == MMX_NO_WALL ? far : walls.left[1],
                                walls.right[1]);
  } else {
    ppu_wide_set_map_edge_split(0, -1, 0, 0);
  }
  ppu_wide_set_map_edges(0, edges, ram16(s_g->ram_cam_drawn), left_x, end);
  /* Na sala do chefe o reflexo pula a folha de dentro da porta (16 px), que
   * refletida virava uma segunda folha: a margem mostra a parede da sala. */
  int leaf = boss && !start ? DOOR_LEAF : 0;
  bool doors = narrow && listed_door_room(ram);
  ppu_wide_set_map_edge_skip(0, doors || left_wall ? DOOR_LEAF : leaf, doors ? DOOR_LEAF : 0);
  /* Na Blast Hornet a câmera do BG2 começa em -512. */
  int bg2_cam = ram16(s_g->ram_bg2_cam_x), bg2_x = bg2_start(ram);
  if (bg2_x < 0) bg2_cam = (int16_t)bg2_cam;
  int bg2_left[2], bg2_right[2] = {-1, -1}, bg2_split = -1; /* linha de telas de cima e a de baixo */
  bg2_left[0] = bg2_left[1] = start ? bg2_x : far;
  bool bg2_ends = false;
  if (s_g->bg2_layout && s_g->playing(ram) && bg2_cam >= 0 && !bg2_narrow()) {
    int top = ram16(s_g->ram_bg2_cam_x + 3) >> 8, first = bg2_cam >> 8, last = (bg2_cam + 255) >> 8;
    for (int i = 0; i < 2; i++) {
      if (!start && bg2_map_ends(ram, first, first - 1, top + i)) bg2_left[i] = first * 256;
      if (bg2_map_ends(ram, last, last + 1, top + i)) bg2_right[i] = (last + 1) * 256;
      bg2_ends = bg2_ends || bg2_left[i] != far || bg2_right[i] >= 0;
    }
    bg2_split = ((top + 1) << 8) & 0x3FF;
  }
  if (walled) {
    if (walls.bg2_left != MMX_NO_WALL) bg2_left[0] = bg2_left[1] = walls.bg2_left;
    bg2_right[0] = bg2_right[1] = walls.bg2_right;
  }
  ppu_wide_set_map_edges(1, (edges || bg2_ends) && ram[s_g->ram_bg2_mode] != BG2_MODE_STAGE, bg2_cam, bg2_left[0],
                         bg2_right[0]);
  ppu_wide_set_map_edge_split(1, bg2_split, bg2_left[1], bg2_right[1]);
  int e = ppu_wide_get_extra();
  mmx_wide_hud_begin();
  if (e > 0 && s_hud_edge) {
    mmx_wide_hud_move(0, 6, 8, 0x34, -e);
    mmx_wide_hud_move(7, 15, 24, 0x36, -e);
    mmx_wide_hud_move(16, 23, 232, 0x34, e);
  }
  mmx_wide_hud_end();
}

static void margin_after_render(void *user) {
  (void)user;
  mmx_wide_hud_restore();
}

void mmx_margin_set_bars(bool on) { s_bars = on; }

void mmx_margin_set_hud_edge(bool on) { s_hud_edge = on; }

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
  int min = ram16(s_g->ram_cam_min_x), max = ram16(s_g->ram_cam_max_x);
  if (s_door_room[0] != min || s_door_room[1] != max) {
    s_door[0] = s_door[1] = false;
    s_door_room[0] = (uint16_t)min;
    s_door_room[1] = (uint16_t)max;
  }
  /* Com a porta ainda objeto (fechando), a beira de fora vem dela. */
  int l = -1, r = -1;
  for (int i = 0; i < ITEM_COUNT; i++) {
    const uint8_t *o = ram + s_g->ram_items + i * ITEM_SIZE;
    if (!o[0] || o[OBJ_ID] != s_g->item_door) continue;
    int sx = (o[5] | (o[6] << 8)) - cam;
    if (sx - 8 > -e && sx - 8 < 40) {
      s_door[0] = true;
      l = sx - 8 + e;
    } else if (sx + 24 > 216 && sx + 24 < 256 + e) {
      s_door[1] = true;
      r = 256 + e - (sx + 24);
    }
  }
  if (!s_door[0] || !s_door[1] || listed_door_room(ram)) return;
  int gl = min - (cam - e), gr = (cam + 256 + e) - (max + 256);
  if (gl > l) l = gl;
  if (gr > r) r = gr;
  if (l > *left) *left = l > e ? e : l;
  if (r > *right) *right = r > e ? e : r;
}

void mmx_margin_bars(int *left, int *right) {
  *left = *right = 0;
  int w, h;
  ppu_wide_image(&w, &h);
  int e = (w - 256) / 2; /* largura do quadro desenhado, não a do próximo */
  if (e <= 0) return;
  /* Fora da fase (título, telas de texto, menus, senha, seleção, apresentação
   * do chefe, tela de pausa) as telas são de 256 pixels: o resto do tilemap só
   * repete ou tem lixo. Margens pretas, como no original. */
  const uint8_t *ram = snes_frame_wram();
  if (!s_g->playing(ram)) {
    *left = *right = e;
    return;
  }
  if (!s_bars || (s_g->open_room && s_g->open_room(ram))) return;
  /* A tela mostra o BG1 de cam - e a cam + 256 + e; a câmera do jogo fica entre
   * min e max, então o que passa de min ou de max + 256 o original nunca
   * mostra (portas, salas de chefe, começo e fim da fase). */
  /* A rolagem da PPU tem 10 bits; os bits de cima vêm da câmera do jogo
   * ($00B4, já a do próximo quadro), escolhendo o valor mais perto dela. */
  int game = ram16(s_g->ram_cam_drawn), hs = ppu_wide_frame_scroll(0) & 1023;
  int cam = (game & ~1023) | hs;
  if (cam - game > 512) cam -= 1024;
  else if (game - cam > 512) cam += 1024;
  int min = ram16(s_g->ram_cam_min_x), max = ram16(s_g->ram_cam_max_x);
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
  MmxMarginWalls walls = {0};
  if (side_walls(ram, &walls)) return;
  if (locked_room(ram)) {
    if (!start) *left = cam - e < 0 ? (e - cam > e ? e : e - cam) : 0;
    door_bars(ram, cam, e, left, right);
    return;
  }
  /* No começo da fase (map_start_room) a margem antes do limite esquerdo é o
   * começo do mapa em espelho (margin_before_render), sem tarja; no fim do mapa
   * (map_end_room), a da direita. */
  int l = start || left_wall_room(ram) ? 0 : min - (cam - e), r = map_end_room(ram) >= 0 ? 0 : cam + e - max;
  {
    /* BG1 vazio desde o limite: a margem é o espelho da parede
     * (margin_before_render liga o preenchimento desse lado), sem tarja. */
    int fl, fr;
    ppu_wide_fill_edges(0, &fl, &fr);
    if (r > 0 && fr <= max + 256 - cam + 8) r = 0;
    if (l > 0 && fl >= min - cam - 8) l = 0;
  }
  *left = l < 0 ? 0 : l > e ? e : l;
  *right = r < 0 ? 0 : r > e ? e : r;
}

/* ---- depuração ---- */

void mmx_margin_trace_objects(long frame, const char *path) {
  static FILE *f;
  static uint8_t was[32];
  if (!f) f = fopen(path, "w");
  if (!f) return;
  const uint8_t *r = snes_frame_wram();
  int cam = ram16(s_g->ram_spawn_cam_x);
  static int last_hp = -1;
  static uint8_t last_ehp[15];
  int hp = r[s_g->ram_player_hp] & 0x7F;
  if (hp != last_hp) fprintf(f, "%ld vidaX %d %d\n", frame, last_hp, hp);
  last_hp = hp;
  for (int i = 0; i < 15; i++) {
    uint8_t e = r[s_g->ram_enemies + i * 0x40 + 0x27] & 0x7F;
    if (r[s_g->ram_enemies + i * 0x40] && e != last_ehp[i]) fprintf(f, "%ld vidaI %d %d %d %d\n", frame, i, r[s_g->ram_enemies + i * 0x40 + 0x0A], last_ehp[i], e);
    last_ehp[i] = e;
  }
  for (int i = 0; i < 31; i++) {
    unsigned base = i < 15 ? s_g->ram_enemies + (unsigned)i * 0x40u : s_g->ram_items + (unsigned)(i - 15) * 0x30u;
    uint8_t on = r[base] != 0;
    if (on != was[i]) {
      int x = r[base + 5] | (r[base + 6] << 8);
      fprintf(f, "%ld %s %d %d %d\n", frame, on ? "nasce" : "some", i, x - cam, r[base + 0x0A]);
      was[i] = on;
    }
  }
  fflush(f);
}

void mmx_margin_init(const MmxMarginGame *game) {
  s_g = game;
  s_wide = game->wide;
  s_wide.screen_256 = mmx_margin_stage_exit;
  s_wide.layer_static = layer_static;
  s_wide.note_game_load = note_game_load;
  s_wide.before_render = margin_before_render;
  s_wide.after_render = margin_after_render;
  snes_hooks_add(game->hook_gfx_event, on_gfx_event, NULL);
  snes_hooks_add(game->hook_gfx_load, on_gfx_load, NULL);
  snes_hooks_add(game->hook_enemy_update, on_enemy_update, NULL);
  for (int i = 0; i < 2; i++)
    snes_hooks_add(game->hook_event_update[i], on_event_update, (void *)&game->event_update_next[i]);
  if (game->hook_clear_enemies) snes_hooks_add(game->hook_clear_enemies, on_clear_enemies, NULL);
  mmx_wide_init(&s_wide);
}

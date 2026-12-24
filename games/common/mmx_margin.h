/*
 * Widescreen do X1, do X2 e do X3: o que as margens mostram e o que os objetos fazem
 * nelas. Fica por cima de mmx_wide (a parte mecânica) e vale para os três
 * jogos, que têm o mesmo motor em outros endereços:
 *
 *   - a tarja preta além dos limites da câmera da sala, e onde ela dá lugar ao
 *     cenário em espelho (começo e fim do mapa, sala do chefe, sala estreita);
 *   - as portas do corredor do chefe;
 *   - o BG2 parado ou redesenhado, que não recebe cargas a mais;
 *   - inimigos e eventos que só podem nascer onde o 4:3 os criaria;
 *   - inimigos que nascem na margem antes de os gráficos deles carregarem;
 *   - as barras da HUD nas bordas.
 *
 * O jogo entra com uma tabela de endereços e as listas da ROM dele
 * (mmx1_wide.c, mmx2_wide.c, mmx3_wide.c). Detalhes em docs/context/mmx1-widescreen.md.
 */
#ifndef MMX_MARGIN_H
#define MMX_MARGIN_H

#include <stdbool.h>
#include <stdint.h>

#include "mmx_wide.h"
#include "snes_hooks.h"

/* Paredes de uma sala (side_walls): o x do mapa em que cada uma começa, antes
 * [0] e a partir [1] da linha y do mapa. Dali para fora a margem repete a
 * parede, em faixas de 16 px; onde é MMX_NO_WALL, mostra o mapa de verdade. */
#define MMX_NO_WALL (-1)
typedef struct MmxMarginWalls {
  int y;
  int left[2], right[2];
  int bg2_left, bg2_right; /* beiras do cenário do BG2, no mapa dele: dali para fora, espelho */
} MmxMarginWalls;

typedef struct MmxMarginGame {
  /* Endereços dos ganchos mecânicos. screen_256, layer_static,
   * note_game_load, before_render e after_render são preenchidos aqui. */
  MmxWideGame wide;

  uint16_t ram_mode;       /* modo do jogo; +1 submodo, +2 estado da fase, +3 passo */
  uint16_t ram_menu;       /* não zero: tela de pausa por cima da fase */
  uint16_t ram_stage;
  uint16_t ram_player_hp;  /* só para a depuração */
  uint16_t ram_boss_bar;   /* objeto do chefe com a barra de vida na tela (0 = sem barra) */
  uint16_t ram_cam_min_x;  /* limites da câmera do BG1 na sala */
  uint16_t ram_cam_max_x;
  uint16_t ram_cam_drawn;  /* câmera X que o NMI manda para o BG1 */
  uint16_t ram_bg2_mode;   /* modo da câmera do BG2 */
  uint16_t ram_bg2_cam_x;
  uint16_t ram_spawn_cam_x; /* câmera que o surgimento usa */
  uint16_t ram_spawn_cam_y;
  uint16_t ram_items;      /* fila de itens: 16 x $30 */
  uint8_t item_door;       /* id da porta da sala do chefe */
  uint16_t ram_enemies;    /* inimigos: 15 x $40 */
  uint16_t ram_events;     /* eventos: 16 x $10 */

  uint32_t gfx_group_table; /* byte com o grupo de gráficos do inimigo id 1 */
  int gfx_group_stride;     /* bytes por id nessa tabela */
  uint32_t hook_gfx_load;   /* STA $7F8200,x: base de tiles do grupo X */
  uint32_t hook_gfx_event;  /* CMP $00,x: o X passou do evento de carga? (A = posição do X) */
  uint32_t hook_enemy_update; /* JMP (tabela,x), X = id * 2, D = objeto */
  uint32_t enemy_update_skip; /* RTS do mesmo banco */
  uint32_t hook_event_update[2]; /* JSR (tabela,x) dos dois laços de eventos */
  uint32_t event_update_next[2];
  uint32_t hook_clear_enemies; /* a porta apaga a fila de inimigos (0 = sem gancho) */
  uint32_t clear_enemies_done; /* fim dessa rotina: SEP #$30; RTL */

  /* Ids que esperam, no primeiro estado, a faixa em que o 4:3 os criaria.
   * Terminadas em 0. */
  const uint8_t *held_enemy_ids;
  const uint8_t *gated_event_ids;

  /* Por fase, stage_count entradas: x da sala do chefe (0xFFFF = não usar) e
   * fim do mapa à direita (-1 = não conferido). */
  const uint16_t *boss_room_x;
  const int16_t *map_end_x;
  int stage_count;
  /* Onde o mapa começa: 0 no X1 e no X2, 256 no X3 (a primeira tela é vazia).
   * bg2_start_x é a câmera do BG2 nesse ponto, por fase (NULL = 0 em todas). */
  int map_start_x;
  const int16_t *bg2_start_x;
  /* Salas de uma tela com chefe que não são a do chefe da fase: espelho dos dois
   * lados. door_room_x (door_rooms por fase, 0xFFFF = nenhuma; pode ser NULL)
   * são as que têm porta, e o espelho pula a folha dela. */
  bool mirror_boss_rooms;
  const uint16_t *door_room_x;
  int door_rooms;

  /* Mapa do BG2 na WRAM: telas de 256 px (32 por linha, um byte cada) e os
   * blocos de cada tela (256 de 2 bytes). Com eles, o BG2 vira espelho na
   * margem a partir de onde o mapa dele acaba. 0 = não usar (X1 e X2, em que
   * nenhum trecho mostrou isso). */
  uint16_t bg2_layout;
  uint16_t bg2_screens;
  bool (*playing)(const uint8_t *ram); /* na fase, com a imagem da fase na tela */
  /* O BG2 guarda fora do 4:3 algo que não pode aparecer. Pode ser NULL. */
  bool (*hide_bg2_margin)(const uint8_t *ram);
  /* O BG2 é um chefe: devolve true e a faixa do tilemap (x em pixels) que pode
   * aparecer na margem, para nada em volta dele entrar. Pode ser NULL. */
  bool (*bg2_margin_range)(const uint8_t *ram, int *x0, int *x1);
  /* Sala em que o mapa continua de verdade além dos limites da câmera: sem
   * tarja. Pode ser NULL. */
  bool (*open_room)(const uint8_t *ram);
  /* Chamada antes de cada quadro desenhado. Pode ser NULL. */
  void (*before_render)(const uint8_t *ram);
  /* Opcional: o que há dos lados da sala atual, quando se sabe pelo mapa da
   * fase. true: vale w no lugar das regras de sala estreita e da tarja. */
  bool (*side_walls)(const uint8_t *ram, MmxMarginWalls *w);
} MmxMarginGame;

/* Registra todos os ganchos, menos os do desenho dos sprites, que são
 * diferentes no X1 e nos jogos com Cx4. game precisa continuar válido. */
void mmx_margin_init(const MmxMarginGame *game);
/* O jogo recomeçou. */
void mmx_margin_reset(void);
/* Depois de carregar um estado ou reiniciar o console: esquece quais grupos de
 * gráficos estão na VRAM até o próximo READY. */
void mmx_margin_after_load(void);

void mmx_margin_set_bars(bool on);     /* tarja além dos limites da câmera */
void mmx_margin_set_hud_edge(bool on); /* barras da HUD nas bordas da tela larga */

/* Tela de 256 px no fim da fase (arma nova), montada com o carregador dela. */
bool mmx_margin_stage_exit(void);
/* A mesma tela já na imagem: a sala do chefe terminou de escurecer. */
bool mmx_margin_weapon_screen(void);
/* O objeto que vai ser desenhado não mostra nada na margem (gancho do desenho,
 * um por objeto). */
bool mmx_margin_hides(SnesHookCpu *c, unsigned obj);

/* Pixels da margem esquerda e da direita do último quadro que ficam além dos
 * limites da câmera. 0 sem widescreen ou sem tarja. Quem pinta é
 * snes_frame_mask_wide, sem cobrir a HUD. */
void mmx_margin_bars(int *left, int *right);

/* MMX_OBJ_TRACE=arquivo: registra cada objeto das filas de inimigos e de itens
 * que surge ou some, com o x na tela, e as mudanças de vida do X e dos
 * inimigos (+$27). Depuração do widescreen e da dificuldade. */
void mmx_margin_trace_objects(long frame, const char *path);

#endif

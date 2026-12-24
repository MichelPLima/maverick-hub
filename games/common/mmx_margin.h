/*
 * Widescreen do X1 e do X2: o que as margens mostram e o que os objetos fazem
 * nelas. Fica por cima de mmx_wide (a parte mecânica) e vale para os dois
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
 * (mmx1_wide.c, mmx2_wide.c). Detalhes em docs/context/mmx1-widescreen.md.
 */
#ifndef MMX_MARGIN_H
#define MMX_MARGIN_H

#include <stdbool.h>
#include <stdint.h>

#include "mmx_wide.h"
#include "snes_hooks.h"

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

  uint32_t gfx_group_table; /* 2 bytes por id de inimigo (a partir do 1); o segundo é o grupo de gráficos */
  uint32_t hook_gfx_load;   /* STA $7F8200,x: base de tiles do grupo X */
  uint32_t hook_gfx_event;  /* CMP $00,x: o X passou do evento de carga? (A = posição do X) */
  uint32_t hook_enemy_update; /* JMP (tabela,x), X = id * 2, D = objeto */
  uint32_t enemy_update_skip; /* RTS do mesmo banco */
  uint32_t hook_event_update[2]; /* JSR (tabela,x) dos dois laços de eventos */
  uint32_t event_update_next[2];

  /* Ids que esperam, no primeiro estado, a faixa em que o 4:3 os criaria.
   * Terminadas em 0. */
  const uint8_t *held_enemy_ids;
  const uint8_t *gated_event_ids;

  /* Por fase, stage_count entradas: x da sala do chefe (0xFFFF = não usar) e
   * fim do mapa à direita (-1 = não conferido). */
  const uint16_t *boss_room_x;
  const int16_t *map_end_x;
  int stage_count;
  /* Salas de uma tela com chefe que não são a do chefe da fase: espelho dos dois
   * lados. door_room_x (por fase, 0xFFFF = nenhuma; pode ser NULL) são as que
   * têm porta, e o espelho pula a folha dela. */
  bool mirror_boss_rooms;
  const uint16_t *door_room_x;

  bool (*playing)(const uint8_t *ram); /* na fase, com a imagem da fase na tela */
  /* O BG2 guarda fora do 4:3 algo que não pode aparecer. Pode ser NULL. */
  bool (*hide_bg2_margin)(const uint8_t *ram);
} MmxMarginGame;

/* Registra todos os ganchos, menos os do desenho dos sprites, que são
 * diferentes nos dois jogos. game precisa continuar válido. */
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

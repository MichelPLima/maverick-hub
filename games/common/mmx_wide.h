/*
 * Widescreen do X1 e do X2: a parte mecânica, igual nos dois jogos.
 *
 * O motor é o mesmo em outros endereços: o carregador do tilemap traz uma
 * coluna ou uma linha por vez na beira da tela, os inimigos surgem por
 * colunas de 32 px e cada objeto pergunta se ainda está na tela. Aqui ficam
 * os ganchos que levam tudo isso para além dos 256 pixels e a HUD que vai
 * para as bordas. O que depende da fase (salas, espelhos, tarja, exceções)
 * fica no módulo do jogo (mmx1_wide.c, mmx2_wide.c). Quem desenha as margens
 * é o fork do PPU (backends/snes/lakesnes). Detalhes em
 * docs/context/mmx1-widescreen.md.
 */
#ifndef MMX_WIDE_H
#define MMX_WIDE_H

#include <stdbool.h>
#include <stdint.h>

#include "snes_frame.h" /* SnesFrameHook */
#include "snes_hooks.h"

typedef struct MmxWideGame {
  /* Carga do tilemap (BG1 e BG2 usam as mesmas rotinas). */
  uint32_t column_left;     /* STA $00: coluna nova na borda esquerda (A = câmera) */
  uint32_t column_right;    /* STA $00: coluna nova na borda direita (A = câmera + 256) */
  uint32_t column_entry;    /* carrega uma coluna de 16 px em x = $00, y = $02 */
  uint32_t column_return;   /* RTS dela */
  uint32_t stream_check;    /* BEQ depois de ver se a câmera cruzou uma coluna */
  uint32_t stream_continue; /* segue para as linhas */
  uint32_t row_entry;       /* carrega uma linha de 288 px a partir de x = $00 */
  uint32_t row_return;      /* RTS dela */
  uint16_t ram_layer;       /* endereço do tilemap: $5000 BG1, $5800 BG2 */
  uint16_t ram_layer_cam_x; /* câmera da camada em carga */
  uint16_t ram_layer_cam_y;
  uint16_t ram_vram_queue;  /* índice da fila de cópias para a VRAM ($7EF000) */
  uint16_t ram_frame;       /* conta NMIs (8 bits) */
  /* Surgimento dos inimigos, por colunas de 32 px. */
  uint32_t spawn_left;      /* STA $00 (A = câmera) */
  uint32_t spawn_right;     /* STA $00 (A = câmera + 256) */
  uint32_t spawn_row_x;     /* STA $00 (A = câmera - 32): início da linha nova */
  uint32_t spawn_row_n;     /* STA $06 (A = 10 colunas) */
  /* Gatilho de câmera: some se a caixa dele está longe da tela. */
  uint32_t cam_trigger_left;  /* STA $08 (A = câmera - 64) */
  uint32_t cam_trigger_right; /* STA $06 (A = câmera + 320) */
  /* "Objeto na tela?": x - câmera + K; CMP #W; BCS fora. O endereço de cada
   * CMP (3 bytes, seguido do BCS). Zero no fim. */
  const uint32_t *onscreen;
  /* Tela de 256 px montada com o carregador da fase: não carrega nada a
   * mais. Pode ser NULL. */
  bool (*screen_256)(void);
  /* A camada (0 BG1, 1 BG2) é um mapa fixo, sem carga. */
  bool (*layer_static)(int layer);
  /* O jogo carregou uma coluna ou linha. Pode ser NULL. */
  void (*note_game_load)(int layer);
  /* O objeto conta como fora da tela mesmo na margem. Pode ser NULL. */
  bool (*force_offscreen)(unsigned obj, unsigned x, unsigned width);
  /* Entre o NMI e a primeira linha e depois da imagem. */
  SnesFrameHook before_render, after_render;
} MmxWideGame;

/* Registra os ganchos. game precisa continuar válido. */
void mmx_wide_init(const MmxWideGame *game);
/* O jogo recomeçou: esquece as faixas carregadas e as filas. */
void mmx_wide_reset(void);
/* Pixels a mais de cada lado no próximo quadro (0 a 96; 0 = desligado). Liga
 * o PPU largo e os ganchos de desenho. */
void mmx_wide_set_extra(int extra);

int mmx_wide_extra(void); /* pixels a mais de cada lado */
int mmx_wide_spawn(void); /* o mesmo, em múltiplos de 32 */
/* Soma delta ao A, com o widescreen ligado (para os STA dos limites). */
bool mmx_wide_add_to_a(SnesHookCpu *c, int delta);
/* Chamar a cada quadro desenhado, em before_render: conta os quadros mesmo
 * quando as cargas não rodam. */
void mmx_wide_frame(void);

/* HUD nas bordas, em before_render: as entradas first a last do OAM que são
 * da barra em x (peças grandes com o atributo attr) andam dx, e a tarja não as
 * cobre. */
void mmx_wide_hud_begin(void);
void mmx_wide_hud_move(int first, int last, int x, uint8_t attr, int dx);
void mmx_wide_hud_end(void);
/* Em after_render: devolve o OAM como estava. */
void mmx_wide_hud_restore(void);

#endif

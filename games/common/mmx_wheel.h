/*
 * Roda de armas do X1, do X2 e do X3: com o analógico direito, uma roda em
 * volta do X mostra as armas que ele tem; apontar e soltar troca, sem pausar.
 * O sub-tanque fica embaixo: soltar nele enche a vida, também sem pausar.
 *
 * A troca é do próprio jogo: um gancho na rotina que confere o L e o R põe a
 * arma pedida e segue pelo caminho normal (cores, gráficos, som, carga
 * desfeita). Nas situações em que o jogo não deixa trocar, o pedido espera um
 * pouco e some. O sub-tanque repete o que a tela de pausa faz: uma unidade de
 * vida a cada dois quadros, com o som do jogo.
 *
 * Os ícones das armas são os da barra de energia do jogo, lidos da ROM na
 * hora de desenhar; nada deles fica no repositório.
 *
 * Opção: "<id>.weapon_wheel" = on|off (padrão off). Endereços em
 * docs/context/roda-de-armas.md.
 */
#ifndef MMX_WHEEL_H
#define MMX_WHEEL_H

#include <stdbool.h>
#include <stdint.h>

#include "app/snes_game.h"

#define MMX_WHEEL_TANK SNES_WHEEL_TANK /* pedido: usar um sub-tanque */

/* O que muda de um jogo para o outro. */
typedef struct MmxWheelGame {
  bool (*playing)(const uint8_t *ram); /* numa fase, sem a tela de pausa */
  uint16_t player;       /* objeto do X: x em +5, y em +8 */
  uint16_t cam_x, cam_y; /* câmera dos sprites */
  uint16_t weapon;       /* arma atual x 2 (0 = buster) */
  uint16_t weapons;      /* a arma k (1 em diante) fica em +2k: bits 0-5 energia, bit 6 = tem */
  uint16_t hp, max_hp, tanks;
  uint16_t blocked;      /* não zero: outro personagem (o Zero do X3); 0 = não existe */
  uint16_t sound_queue, sound_queue_wr;
  uint8_t tank_sound;    /* som de cada unidade de vida */
  int count;             /* armas além do buster: 8 a 10 */
  const char *const *names; /* da arma 1 em diante */
  /* Rotina do L e do R: hook lê os botões (LDA $3A). select_weapon e
   * select_buster são os caminhos da arma já escolhida em weapon. Com leave
   * (X3), o pedido passa antes por ele (desfaz a Hyper Charge) e
   * leave_done é onde o caminho normal continua. */
  uint32_t hook, select_weapon, select_buster, leave, leave_done;
  /* Gráficos: tabela de listas de envio à VRAM (arma k no índice $3E + 2k) e
   * tabela de paletas ($40 + 2k), as duas no banco 6; onde na VRAM ficam as
   * duas metades do ícone da barra. */
  uint16_t gfx_table, pal_table;
  uint8_t pal_bank;
  uint16_t icon_top, icon_bottom;
} MmxWheelGame;

/* Registra os ganchos. game precisa continuar válido. */
void mmx_wheel_init(const MmxWheelGame *game);
void mmx_wheel_set_enabled(bool on);
bool mmx_wheel_enabled(void);
/* Esquece o pedido em andamento (save state, jogo recomeçado). */
void mmx_wheel_reset(void);

/* Antes de cada quadro: o analógico (-1 a 1, y para baixo). */
void mmx_wheel_update(float x, float y);
/* Atalho direto: 0 = buster, 1 em diante a arma, MMX_WHEEL_TANK. Vale mesmo
 * com a roda fechada; arma que o X não tem não faz nada. */
void mmx_wheel_select(int slot);
/* O mesmo, sem depender da opção (treino de chefes). */
void mmx_wheel_force(int slot);
/* Treino: enche a vida e as armas (as count primeiras, e o X passa a tê-las), e
 * pede uma arma até ela estar na mão. */
void mmx_wheel_refill(int count);
bool mmx_wheel_hold(int slot);

/* Depois do jogo, nas camadas do vídeo. */
void mmx_wheel_draw(int fw, int fh);

#endif

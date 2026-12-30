/*
 * Roda de armas do X4 ao X6: troca de arma e tanques sem pausar. A roda em
 * si é de core/ui/wheel.h; o desenho com os ícones do jogo, de
 * xps_wheel_view.c. O que muda de um jogo para o outro está num XpsWheelGame
 * (games/<jogo>/src/<jogo>_wheel.c).
 *
 * A troca é a do próprio jogo: na rotina que lê o L1 e o R1, o pedido entra
 * como "próxima arma" com só a arma pedida disponível. Som, cores e carga
 * desfeita continuam por conta dele, e quando ele não deixa trocar o pedido
 * espera um pouco e some. Os tanques repetem o que a tela de pausa faz.
 */
#ifndef XPS_WHEEL_H
#define XPS_WHEEL_H

#include "xps.h"

enum {
  XPS_WHEEL_BUSTER = 0, /* 1 a 8: as armas, com o número que o jogo dá a elas */
  XPS_WHEEL_TANK = 100, /* enche a vida */
  XPS_WHEEL_WTANK,      /* enche as armas */
};

/* Um desenho do HUD: a peça, o lugar dela (de onde vem a paleta) e o endereço
 * das cores, ou 0 para as que estão na VRAM. */
typedef struct XpsWheelIcon {
  uint32_t piece, place, colors;
  bool weapon_sheet; /* X6: as peças das armas ficam num arquivo e numa página só delas */
} XpsWheelIcon;

typedef struct XpsWheelGame {
  uint32_t player;
  uint32_t owned;                    /* u8: um bit por arma */
  uint32_t energy, energy_size;      /* nove, da Giga Attack à arma 8; em bytes */
  uint32_t tanks, items;             /* dois de vida (bit 7: tem) e o das armas; u16, 0x4000: tem o das armas */
  uint32_t frame_counter;            /* quadros de jogo */
  uint32_t layers, hud_places;
  int tank_gain;                     /* energia que o tanque das armas dá por vez */
  /* A procura do jogo não dá a volta: a troca parte do buster. */
  bool from_buster;

  uint32_t fn_select[2];             /* a0: jogador; lê os botões de troca (a segunda, a do Zero, ou 0) */
  uint32_t fn_tick;                  /* uma vez por quadro de jogo, fora da pausa */
  uint32_t fn_sound;                 /* a0 = 0, a1 = som, a2 = 0 */

  bool (*ready)(const Psx *p);       /* jogando, com o personagem no controle */
  int (*max_hp)(const Psx *p);
  int (*max_energy)(const Psx *p);
  /* Bit da arma em owned; 0: este personagem não escolhe essa arma. */
  uint32_t (*weapon_bit)(const Psx *p, int weapon);
  const char *(*weapon_name)(const Psx *p, int weapon); /* 0: o tiro normal ou o sabre */
  XpsWheelIcon (*weapon_icon)(const Psx *p, int weapon); /* 1 a 8 */
  /* O emblema do personagem, na vaga do buster. */
  void (*buster_icon)(const Psx *p, uint32_t *icon);
} XpsWheelGame;

void xps_wheel_install(PsxBlockFn *table, const XpsWheelGame *game);
const XpsWheelGame *xps_wheel_game(void);
void xps_wheel_reset(void); /* esquece os pedidos (estado carregado, jogo recomeçado) */

bool xps_wheel_ready(const Psx *p);
bool xps_wheel_exists(const Psx *p, int slot); /* o personagem tem essa vaga na roda */
bool xps_wheel_owned(const Psx *p, int slot);
/* Adianta escolher: tem energia, ou falta o que encher. */
bool xps_wheel_useful(const Psx *p, int slot);
float xps_wheel_energy(const Psx *p, int slot); /* 0 a 1 */
void xps_wheel_request(const Psx *p, int slot);

/* Para o buster_icon: desenha uma peça do HUD num quadro de 64 x 64, com a
 * origem dela no meio, e copia um pedaço para o miolo da vaga. */
#define XPS_WHEEL_CANVAS 64
void xps_wheel_hud_piece(const Psx *p, XpsWheelIcon icon, uint32_t canvas[XPS_WHEEL_CANVAS * XPS_WHEEL_CANVAS]);
void xps_wheel_put_center(uint32_t *icon, const uint32_t *canvas, int x0, int y0, int x1, int y1);
/* Também para o buster_icon: um X ou um Z com as cores de um lugar do HUD. */
void xps_wheel_letter(const Psx *p, uint32_t place, bool zero, uint32_t *icon);

/* --- na tela (xps_wheel_view.c) ----------------------------------------------------- */

void xps_wheel_set_enabled(bool on); /* opção <jogo>.weapon_wheel */
bool xps_wheel_enabled(void);
/* Antes de cada quadro: o analógico direito (-1 a 1, y para baixo). */
void xps_wheel_update(const Psx *p, float x, float y);
/* Teclas 0 a 9 e T: a vaga, sem abrir a roda. */
void xps_wheel_select(const Psx *p, int slot);
void xps_wheel_draw(const Psx *p);

#endif

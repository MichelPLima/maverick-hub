/*
 * Aprimoramentos visuais do X1 e do X2 que acompanham os objetos do jogo.
 * Detalhes da técnica em docs/context/mmx1-brilho.md. Só muda a apresentação:
 * os ganchos só leem a RAM, e a imagem do jogo (--shot) não muda. As opções
 * são as de cada jogo ("mmx1.visual.*", "mmx2.visual.*").
 *
 * visual.glow (off, soft, normal, strong; padrão off): os tiros do X e
 *   as faíscas da carga brilham com a própria cor e deixam um rastro curto.
 * visual.glow_world (off, on): o mesmo nos tiros dos inimigos, nas
 *   explosões e nos itens (cápsula, sub-tanque, coração).
 * visual.charge_aura (off, on): aura em volta do X, na cor da carga,
 *   enquanto o tiro carrega.
 * visual.dash_trail (off, on): imagens do X que ficam para trás no dash.
 * visual.scene_light (off, on): os tiros, a carga e as explosões
 *   iluminam o cenário e os objetos em volta (o fundo distante menos, a HUD
 *   não), pelo mapa de camadas da PPU.
 * visual.glow_scenery (off, on): cores do cenário que são luz (lava,
 *   lâmpadas; catálogo por fase em mmx1_scenery.c, só no X1) brilham e, com a luz no
 *   cenário, iluminam em volta.
 * visual.depth (off, on): o fundo distante (BG2) fica um pouco
 *   desfocado, menos saturado e puxado para a cor média dele, como se
 *   estivesse longe.
 * visual.x_shadow (off, on): os tiros, a carga e as explosões perto do X
 *   projetam a sombra dele no cenário.
 */
#ifndef MMX_GLOW_H
#define MMX_GLOW_H

#include <stdbool.h>
#include <stdint.h>

#include "app/snes_game.h" /* SnesPresent */

/* O que é cada objeto. */
enum {
  MMX_GLOW_NONE,
  MMX_GLOW_XSHOT,  /* tiro do X */
  MMX_GLOW_CHARGE, /* faíscas da carga */
  MMX_GLOW_ESHOT,  /* tiro de inimigo */
  MMX_GLOW_ITEM,
  MMX_GLOW_FX,     /* explosão, estouro */
  MMX_GLOW_PLAYER  /* o X (e a armadura em que está montado) */
};

/* O que muda de um jogo para o outro. */
typedef struct MmxGlowGame {
  /* Numa fase, sem a tela de pausa. */
  bool (*playing)(const uint8_t *ram);
  /* Categoria (MMX_GLOW_*) do objeto que está sendo desenhado. */
  int (*category)(uint16_t obj, const uint8_t *ram);
  /* O X no dash, ou no pulo com a velocidade dele. */
  bool (*dashing)(const uint8_t *ram);
  /* Cenário que brilha: ver mmx1_scenery.h. NULL: o jogo não tem catálogo. */
  bool (*scenery)(const uint8_t *ram, uint8_t glow[5][256], uint8_t emit[5][256]);
  uint16_t player;               /* objeto do X: as partes dele contam como um só */
  uint16_t charge;               /* objeto das faíscas da carga */
  uint16_t shot_first, shot_end; /* fila dos tiros do X */
  uint16_t cam_x, cam_y;         /* câmera dos sprites (RAM) */
  uint16_t stage;                /* número da fase (RAM) */
} MmxGlowGame;

/* game precisa continuar válido. O dono de cada sprite vem de mmx_sprites. */
void mmx_glow_init(const MmxGlowGame *game);
/* Esquece o que foi visto (o jogo recomeçou). */
void mmx_glow_reset(void);
/* Lê as oito opções "<id>.visual.*" (começo da partida). */
void mmx_glow_load_options(const Options *o, const char *id);
/* Uma opção mudou no menu; key inteira ("mmx1.visual.glow"). Chave que não é
 * daqui não faz nada. */
void mmx_glow_apply_option(const Options *o, const char *key);
/* Desliga tudo (volta ao hub). */
void mmx_glow_off(void);
bool mmx_glow_enabled(void);

/* Depois de snes_frame_run e da tarja do widescreen: acha a posição e a cor
 * de cada tiro na imagem do quadro e anda o histórico dos rastros. */
void mmx_glow_after_frame(void);

/* Depois de video_upload_game: manda a máscara e os rastros dessa imagem (w x
 * h, a mesma que foi enviada). Desligado, não faz nada. */
void mmx_glow_present(SnesPresent which, int w, int h);

/* Antes de video_upload_game: a imagem com o rastro do dash por cima (uma
 * cópia), ou a própria img se não há rastro. */
const uint32_t *mmx_glow_image(SnesPresent which, const uint32_t *img, int w, int h);

extern const char *const mmx_glow_values[];
extern const char *const mmx_glow_labels[];

#endif

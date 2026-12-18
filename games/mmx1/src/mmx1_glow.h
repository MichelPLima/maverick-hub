/*
 * Aprimoramentos visuais do X1 que acompanham os objetos do jogo. Detalhes da
 * ROM e da técnica em docs/context/mmx1-brilho.md. Só muda a apresentação:
 * os ganchos só leem a RAM, e a imagem do jogo (--shot) não muda.
 *
 * mmx1.visual.glow (off, soft, normal, strong; padrão off): os tiros do X e
 *   as faíscas da carga brilham com a própria cor e deixam um rastro curto.
 * mmx1.visual.glow_world (off, on): o mesmo nos tiros dos inimigos, nas
 *   explosões e nos itens (cápsula, sub-tanque, coração).
 * mmx1.visual.charge_aura (off, on): aura em volta do X, na cor da carga,
 *   enquanto o tiro carrega.
 * mmx1.visual.dash_trail (off, on): imagens do X que ficam para trás no dash.
 * mmx1.visual.scene_light (off, on): os tiros, a carga e as explosões
 *   iluminam o cenário e os objetos em volta (o fundo distante menos, a HUD
 *   não), pelo mapa de camadas da PPU.
 * mmx1.visual.glow_scenery (off, on): cores do cenário que são luz (lava,
 *   lâmpadas; catálogo por fase em mmx1_scenery.c) brilham e, com a luz no
 *   cenário, iluminam em volta.
 * mmx1.visual.depth (off, on): o fundo distante (BG2) fica um pouco
 *   desfocado, menos saturado e puxado para a cor média dele, como se
 *   estivesse longe.
 * mmx1.visual.x_shadow (off, on): os tiros, a carga e as explosões perto do X
 *   projetam a sombra dele no cenário.
 */
#ifndef MMX1_GLOW_H
#define MMX1_GLOW_H

#include <stdbool.h>
#include <stdint.h>

/* Registra os ganchos (antes de snes_hooks_install). */
void mmx1_glow_init(void);
/* Esquece o que foi visto (o jogo recomeçou). */
void mmx1_glow_reset(void);
/* Nome do nível ("off", "soft", "normal", "strong"); desconhecido = off. */
void mmx1_glow_set(const char *name);
void mmx1_glow_set_world(bool on);
void mmx1_glow_set_aura(bool on);
void mmx1_glow_set_trail(bool on);
void mmx1_glow_set_light(bool on);
void mmx1_glow_set_scenery(bool on);
void mmx1_glow_set_depth(bool on);
void mmx1_glow_set_shadow(bool on);
bool mmx1_glow_enabled(void);

/* Depois de snes_frame_run e da tarja do widescreen: acha a posição e a cor
 * de cada tiro na imagem do quadro e anda o histórico dos rastros. */
void mmx1_glow_after_frame(void);

/* Qual imagem foi enviada ao vídeo (com 120 fps a tela mostra o quadro
 * anterior, depois o do meio). */
typedef enum Mmx1GlowImage {
  MMX1_GLOW_CURRENT,  /* a do último quadro (snes_frame_image) */
  MMX1_GLOW_PREVIOUS, /* a do quadro anterior (guardada pelo 120 fps) */
  MMX1_GLOW_MIDDLE,   /* a do meio (snes_frame_interp) */
} Mmx1GlowImage;

/* Depois de video_upload_game: manda a máscara e os rastros dessa imagem (w x
 * h, a mesma que foi enviada). Desligado, não faz nada. */
void mmx1_glow_present(Mmx1GlowImage which, int w, int h);

/* Antes de video_upload_game: a imagem com o rastro do dash por cima (uma
 * cópia), ou a própria img se não há rastro. */
const uint32_t *mmx1_glow_image(Mmx1GlowImage which, const uint32_t *img, int w, int h);

extern const char *const mmx1_glow_values[];
extern const char *const mmx1_glow_labels[];

#endif

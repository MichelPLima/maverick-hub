/*
 * Aprimoramentos visuais dos jogos de PlayStation: brilho dos tiros e das
 * explosões, aura da carga, luz no cenário, cenário que brilha, profundidade e
 * sombra do personagem. As contas são as dos jogos do SNES
 * (core/video/glow_fx.h) e as opções também ("<id>.visual.*").
 *
 * Só muda a apresentação. O jogo diz o que é cada código do mapa que a cena
 * faz ao lado da imagem (psx_scene.h, psx_scene_marks).
 */
#ifndef MMX_BACKENDS_PSX_GLOW_H
#define MMX_BACKENDS_PSX_GLOW_H

#include "options/options.h"
#include "psx.h"
#include "video/glow_fx.h"

#ifdef __cplusplus
extern "C" {
#endif

/* O que é cada código, além dos objetos de glow_fx.h (GLOW_*). */
enum {
  PSX_GLOW_OBJECT = GLOW_KINDS, /* outro objeto: recebe luz e projeta sombra */
  PSX_GLOW_TERRAIN,             /* cenário no plano dos personagens */
  PSX_GLOW_FAR,                 /* fundo distante */
  PSX_GLOW_FRONT,               /* cenário na frente dos personagens */
  PSX_GLOW_KINDS
};

/* Cenário que é luz: os pixels com o canal mais forte acima de low e a
 * diferença entre ele e o mais fraco acima de sat (0: qualquer cor) brilham e
 * iluminam em volta, até glow e emit. Tudo de 0 a 255. */
typedef struct PsxGlowScenery {
  uint8_t low, sat;
  uint8_t glow, emit; /* os dois em 0: não é luz */
} PsxGlowScenery;

/* A tela mostrada agora. */
typedef struct PsxGlowInfo {
  bool playing;  /* numa fase, sem a tela de pausa */
  bool charging; /* o tiro está carregando */
  uint8_t kind[256];
  uint32_t object[256]; /* o objeto de cada código, o mesmo de um quadro para outro */
  PsxGlowScenery scenery[256];
} PsxGlowInfo;

typedef struct PsxGlowGame {
  const char *id;
  void (*info)(const Psx *p, PsxGlowInfo *out);
} PsxGlowGame;

void psx_glow_init(const PsxGlowGame *game, const Options *o);
void psx_glow_apply_option(const Options *o, const char *key);
void psx_glow_off(void);
/* Alguma opção ligada: a cena precisa do mapa. */
bool psx_glow_enabled(void);
/* O estado do console foi trocado. */
void psx_glow_reset(void);

/* O jogo mostrou um quadro novo: img é a imagem dele. */
void psx_glow_after_frame(const Psx *p, const uint32_t *img, int w, int h);

typedef enum PsxGlowWhich { PSX_GLOW_CURRENT, PSX_GLOW_PREVIOUS, PSX_GLOW_MIDDLE } PsxGlowWhich;
/* Depois de video_upload_game dessa imagem. */
void psx_glow_present(const Psx *p, PsxGlowWhich which, int w, int h);

#ifdef __cplusplus
}
#endif

#endif

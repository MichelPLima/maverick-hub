/*
 * Tela inicial do hub: a lista dos jogos e a escolha da ROM de cada um.
 *
 * A ROM chega arrastada para a janela no desktop. No Android, ela virá do
 * seletor de arquivos do sistema. O hub confere o SHA-256 contra o rom.toml do
 * jogo e guarda o caminho nas opções ("rom.<id>"). Os jogos sem módulo
 * aparecem como "em breve".
 */
#ifndef MMX_CORE_HUB_H
#define MMX_CORE_HUB_H

#include <stdbool.h>

#include "input/input.h"
#include "options/options.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct HubGame {
  const char *id;       /* "mmx1": chave rom.<id> nas opções */
  const char *title;    /* "Mega Man X" */
  const char *platform; /* "SNES", "PlayStation" */
  int year;
  const char *rom_toml; /* texto do rom.toml do jogo; NULL = ainda não disponível */
} HubGame;

typedef enum HubEvent {
  HUB_EVENT_NONE,
  HUB_EVENT_LAUNCH, /* jogar games[selected], ROM conferida em rom_path */
  HUB_EVENT_ROM_SET, /* ROM nova conferida: gravar options rom.<id> = rom_path */
  HUB_EVENT_OPTIONS, /* abrir as opções de games[selected] (engrenagem, Tab ou Y) */
  HUB_EVENT_PROFILE, /* trocar o modo Original / Remaster (want_profile) */
  HUB_EVENT_QUIT,
} HubEvent;

typedef struct Hub {
  const HubGame *games;
  int count;
  int selected;
  char rom_path[1024];
  char status[256];
  bool status_error;
  int want_profile; /* o modo tocado na tela (Profile), ou -1: o próximo */
} Hub;

void hub_init(Hub *h, const HubGame *games, int count);
HubEvent hub_handle(Hub *h, InputAction a, const Options *o);
/* Arquivo arrastado para a janela: confere para o jogo selecionado. */
HubEvent hub_drop_file(Hub *h, const char *path);
void hub_draw(const Hub *h, const Options *o, int fb_w, int fb_h);
/* Por cima do hub enquanto um disco é copiado e conferido. */
void hub_draw_wait(int fb_w, int fb_h);

/* A ROM guardada para o jogo existe e confere? Preenche h->rom_path. */
bool hub_check_saved_rom(Hub *h, int game, const Options *o);

#ifdef __cplusplus
}
#endif

#endif

/*
 * Host do hub: janela SDL2 com contexto OpenGL (3.3 core no desktop, ES 3.0 no
 * Android), eventos e ritmo dos quadros. Em modo headless não abre janela
 * nem áudio, e host_wait_frame volta na hora.
 */
#ifndef MMX_CORE_HOST_H
#define MMX_CORE_HOST_H

#include <stdbool.h>

#include "input/input.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct HostConfig {
  const char *title;
  bool headless;
  bool fullscreen;
  bool vsync;
  int window_w, window_h; /* tamanho inicial da janela */
} HostConfig;

bool host_init(const HostConfig *cfg);
void host_shutdown(void);
bool host_is_headless(void);
/* O contexto é OpenGL ES (Android), não OpenGL core. */
bool host_is_gles(void);

/* Trata os eventos pendentes. As ações do hub vão para actions (até max) e o
 * número delas é devolvido. */
int host_poll(InputAction *actions, int max);

/* Caminho do último arquivo arrastado (INPUT_ACTION_DROP_FILE). */
const char *host_dropped_file(void);

/* Abre o seletor de arquivos do sistema, quando há um (Android). O arquivo
 * escolhido chega depois como INPUT_ACTION_DROP_FILE. Devolve false onde não
 * há seletor (desktop: o usuário arrasta o arquivo para a janela). */
bool host_request_file(void);

/* Abre o seletor de pastas do sistema, quando há um (Android). A cópia da
 * pasta chega depois como INPUT_ACTION_DROP_FILE. Devolve false onde não há
 * seletor (desktop: o usuário arrasta a pasta para a janela). */
bool host_request_folder(void);

/* Um disco escolhido pelo seletor está sendo copiado (Android). */
bool host_fetching(void);

/* Arquivo escolhido pelo seletor (cópia temporária na pasta do app) e já
 * conferido: muda o nome para name, na mesma pasta, e devolve o caminho novo.
 * Qualquer outro caminho volta como veio. */
const char *host_adopt_file(const char *path, const char *name);

/* Arquivo escolhido pelo seletor que não serviu: apaga a cópia temporária (um
 * disco tem centenas de MB). Em qualquer outro caminho não mexe. */
void host_discard_file(const char *path);

/* Abre a pasta no gerenciador de arquivos do sistema (desktop). false onde
 * não dá (Android: a pasta do app só abre pelo USB). */
bool host_open_folder(const char *path);

/* Tamanho do framebuffer em pixels (HiDPI incluído). */
void host_drawable_size(int *w, int *h);
void host_present(void);

void host_set_fullscreen(bool on);
bool host_is_fullscreen(void);
/* Muda o tamanho da janela (em pixels da tela) e a centraliza. Nada em tela
 * cheia. */
void host_set_window_size(int w, int h);

/* Espera o próximo quadro de um relógio de hz quadros por segundo. */
void host_wait_frame(double hz);
/* Com vsync, quantas atualizações da tela cabem em um quadro de hz (2 numa
 * tela de 120 Hz para um jogo de 60), se a taxa da tela for um múltiplo
 * inteiro dela; 0 se não for (ou sem vsync): aí o relógio dá o ritmo. */
int host_vsync_multiple(double hz);
/* Taxa da tela em Hz (0 = desconhecida) e se o vsync está ligado. */
int host_display_hz(void);
bool host_vsync(void);

/* Pasta de dados do usuário (termina em separador); "" se indisponível. Vale
 * também antes do host_init. No Android é a pasta externa do app. */
const char *host_pref_path(void);

/* No Android, manda stdout e stderr para o logcat (marca "maverick-hub"). Nada nos
 * outros sistemas. Chamar no começo do main. */
void host_log_to_system(void);

#ifdef __cplusplus
}
#endif

#endif

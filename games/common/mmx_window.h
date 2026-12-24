/*
 * Janelas da PPU que o jogo muda a cada linha por HDMA (fachos de luz do X2 e
 * do X3, lâmpadas da fase do Spark Mandrill no X1), para a parte delas que cai
 * nas margens do widescreen (ppu_wide_set_window_lines).
 */
#ifndef MMX_WINDOW_H
#define MMX_WINDOW_H

#include <stdint.h>

#define MMX_WINDOWS 2       /* 0: $2126/$2127; 1: $2128/$2129 */
#define MMX_WINDOW_LINES 224

/* Os valores que o HDMA vai pôr nas beiras da janela window, linha a linha
 * (left e right com MMX_WINDOW_LINES bytes). list: endereço, na WRAM, da lista
 * dos canais de HDMA que o jogo copia para $43x0 no NMI, 7 bytes cada (ligado,
 * modo, registrador, tabela, banco, banco dos dados). Devolve quantas linhas a
 * tabela cobre; 0 com o canal desligado ou de outro formato. */
int mmx_window_hdma_lines(const uint8_t *ram, unsigned list, int window, uint8_t *left, uint8_t *right);

/* A margem volta a copiar a beira do 4:3 nas duas janelas. */
void mmx_window_clear(void);

#endif

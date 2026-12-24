/*
 * Lâmpadas dos vaga-lumes da fase do Spark Mandrill no widescreen (inimigo
 * $37, código em $87:A4xx).
 *
 * No escuro, cada vaga-lume aceso abre uma janela da PPU em que o cenário
 * aparece claro: da lâmpada até a beira da tela, para trás dele. O jogo faz as
 * contas para a tela de 256 pixels: só acende quando a lâmpada entra nela,
 * corta a posição em 0 quando ela sai pela esquerda e deixa a conta de 8 bits
 * dar a volta quando ela passa da direita. Com as margens, o vaga-lume entrava
 * apagado, a luz se soltava dele na esquerda (um vão escuro até a coluna 0) e
 * na direita a faixa clara pulava para o lado errado.
 *
 * Aqui a lâmpada acende ao entrar na tela larga e a janela segue a posição de
 * verdade dela, dentro e fora do 4:3. Com o widescreen desligado nada muda.
 */
#ifndef MMX1_LAMP_H
#define MMX1_LAMP_H

#include <stdint.h>

void mmx1_lamp_init(void); /* registra os ganchos */
void mmx1_lamp_reset(void);
/* Antes de desenhar cada quadro (MmxMarginGame.before_render). */
void mmx1_lamp_before_render(const uint8_t *ram);

#endif

/*
 * Itens da fase no widescreen do X1: na margem direita da tela larga, na
 * altura da barra de vida, um emblema para cada item da fase que ainda falta
 * pegar (coração, sub-tanque, peça da armadura). Na seleção de fases vale a
 * fase do cursor; jogando e na tela de pausa, a fase atual. Some na luta com
 * chefe (a barra dele fica ali) e quando a fase não tem nada faltando.
 *
 * Os emblemas são arte própria no estilo da HUD original (contorno escuro,
 * moldura branca com chanfro cinza, como o emblema do X embaixo da barra de
 * vida), desenhados na imagem larga em pixels do SNES: passam pelos filtros e
 * escurecem nos fades junto com o jogo. Endereços e tabela das fases em
 * docs/context/mmx1-widescreen.md, seção "Itens da fase".
 *
 * Opção: mmx1.widescreen.items = on|off (padrão on; só aparece com o
 * widescreen ligado).
 */
#ifndef MMX1_ITEMS_H
#define MMX1_ITEMS_H

#include <stdbool.h>

/* Registra o desenho por cima da imagem larga (snes_frame_set_overlay). */
void mmx1_items_init(void);
void mmx1_items_set_enabled(bool on);

#endif

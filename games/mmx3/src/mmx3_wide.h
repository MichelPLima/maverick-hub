/*
 * Widescreen do X3: os endereços e as listas da ROM para games/common
 * (mmx_wide, a parte mecânica; mmx_margin, o que as margens mostram) e o
 * recorte dos sprites no programa do Cx4 (mmx_cx4_sprites). Detalhes em
 * docs/context/mmx3-motor.md, "Widescreen".
 *
 * Opções:
 *   mmx3.widescreen = on|off        (padrão off)
 *   mmx3.widescreen.extra = n       (pixels a mais de cada lado; padrão: o que
 *                                    a janela pedir, até 96)
 *   mmx3.widescreen.hud = edge|center (padrão edge: as barras da HUD vão
 *                                    para as bordas da tela larga)
 *   mmx3.widescreen.bars = on|off   (padrão on: tarja preta na margem que fica
 *                                    além dos limites da câmera da sala)
 */
#ifndef MMX3_WIDE_H
#define MMX3_WIDE_H

/* Rotina que põe o objeto X na lista do Cx4 (games/common/mmx_cx4_sprites). */
#define MMX3_LIST_OBJECT 0x038F70

/* Registra os ganchos (antes de snes_hooks_install, depois de
 * cx4_hooks_clear). */
void mmx3_wide_init(void);
/* Esquece as faixas carregadas e as filas (o jogo recomeçou). */
void mmx3_wide_reset(void);
/* Depois de carregar um estado ou reiniciar o console. */
void mmx3_wide_after_load(void);
/* De volta ao hub: tira o PPU largo e os ganchos de desenho. */
void mmx3_wide_leave(void);

#endif

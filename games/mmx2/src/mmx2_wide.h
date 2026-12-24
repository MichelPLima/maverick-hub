/*
 * Widescreen do X2: os endereços e as listas da ROM para games/common
 * (mmx_wide, a parte mecânica; mmx_margin, o que as margens mostram) e o
 * recorte dos sprites no programa do Cx4 (mmx_cx4_sprites). Detalhes em
 * docs/context/mmx2-motor.md, "Widescreen".
 *
 * Opções:
 *   mmx2.widescreen = on|off        (padrão off)
 *   mmx2.widescreen.extra = n       (pixels a mais de cada lado; padrão: o que
 *                                    a janela pedir, até 96)
 *   mmx2.widescreen.hud = edge|center (padrão edge: as barras da HUD vão
 *                                    para as bordas da tela larga)
 *   mmx2.widescreen.bars = on|off   (padrão on: tarja preta na margem que fica
 *                                    além dos limites da câmera da sala)
 */
#ifndef MMX2_WIDE_H
#define MMX2_WIDE_H

/* Rotina que põe o objeto X na lista do Cx4 (games/common/mmx_cx4_sprites). */
#define MMX2_LIST_OBJECT 0x00D42A

/* Registra os ganchos (antes de snes_hooks_install, depois de
 * cx4_hooks_clear). */
void mmx2_wide_init(void);
/* Esquece as faixas carregadas e as filas (o jogo recomeçou). */
void mmx2_wide_reset(void);
/* Depois de carregar um estado ou reiniciar o console. */
void mmx2_wide_after_load(void);
/* De volta ao hub: tira o PPU largo e os ganchos de desenho. */
void mmx2_wide_leave(void);

#endif

/*
 * Painel de desempenho (opção video.perf_hud): mostra, num canto da tela, os
 * quadros do jogo por segundo, as imagens diferentes mostradas por segundo
 * (120 com o 120 fps funcionando), o tempo da emulação e a taxa da tela.
 * Os números são medidos de verdade, a cada meio segundo.
 */
#ifndef MMX_CORE_PERF_HUD_H
#define MMX_CORE_PERF_HUD_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void perf_hud_set_enabled(bool on);
bool perf_hud_enabled(void);
/* Um quadro do jogo rodou, levando emu_ms na emulação. */
void perf_hud_frame(double emu_ms);
/* Uma troca de buffers; new_image = imagem diferente da anterior. */
void perf_hud_present(bool new_image);
/* Taxa da tela, para mostrar junto. */
void perf_hud_set_display_hz(int hz);
void perf_hud_draw(int fb_w, int fb_h);

#ifdef __cplusplus
}
#endif

#endif

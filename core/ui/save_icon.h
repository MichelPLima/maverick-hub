/*
 * Aviso de gravação: um disquete no canto superior direito da imagem do jogo
 * por uns dois segundos, depois que o jogo grava (salvamento automático,
 * save state). Arte própria, em pixels do jogo: acompanha a escala da tela.
 */
#ifndef MMX_CORE_SAVE_ICON_H
#define MMX_CORE_SAVE_ICON_H

#ifdef __cplusplus
extern "C" {
#endif

/* Mostra o disquete a partir de agora. */
void save_icon_show(void);
/* Desenha, se estiver na hora (depois de video_begin, antes de video_end). */
void save_icon_draw(void);

/* Rebobinando: duas setas para trás no alto da imagem e quantos segundos ainda
 * dá para voltar. */
void rewind_icon_draw(float seconds);

#ifdef __cplusplus
}
#endif

#endif

/* Aviso de gravação: ver save_icon.h. */
#include "save_icon.h"

#include <SDL.h>
#include <stdint.h>

#include "video/video.h"

#define ICON_W 11
#define ICON_H 11
#define MARGIN 2        /* pixels do jogo até a borda: fica acima da linha 12 */
#define SHOW_MS 1600    /* inteiro */
#define FADE_MS 400     /* depois, some aos poucos */

/* Disquete de 11 x 11: corpo azul, janela de metal no alto, etiqueta branca
 * com duas linhas e o canto cortado. */
static const char *const k_icon[ICON_H] = {
    "kkkkkkkkkk.", "kbsssssdbkk", "kbsssssdbbk", "kbsssssdbbk", "kbbbbbbbbbk", "kbwwwwwwwbk",
    "kbwgggggwbk", "kbwwwwwwwbk", "kbwggggwwbk", "kbwwwwwwwbk", "kkkkkkkkkkk",
};

static int s_image = -1;
static Uint64 s_shown; /* SDL_GetTicks64 do pedido; 0 = escondido */

static uint32_t color(char c) {
  /* Bytes R,G,B,A na memória. */
  switch (c) {
    case 'k': return 0xFF281410u; /* contorno */
    case 'b': return 0xFFD05A28u; /* azul */
    case 's': return 0xFFD0C8C0u; /* metal */
    case 'd': return 0xFF403830u; /* fresta */
    case 'w': return 0xFFF8F8F8u; /* etiqueta */
    case 'g': return 0xFFA09890u; /* linhas da etiqueta */
    default: return 0;
  }
}

void save_icon_show(void) {
  s_shown = SDL_GetTicks64();
  if (!s_shown) s_shown = 1;
}

void save_icon_draw(void) {
  if (!s_shown) return;
  Uint64 t = SDL_GetTicks64() - s_shown;
  if (t >= SHOW_MS + FADE_MS) {
    s_shown = 0;
    return;
  }
  if (s_image < 0) {
    uint32_t px[ICON_W * ICON_H];
    for (int y = 0; y < ICON_H; y++)
      for (int x = 0; x < ICON_W; x++) px[y * ICON_W + x] = color(k_icon[y][x]);
    s_image = video_image_create(px, ICON_W, ICON_H);
    if (s_image < 0) return;
  }
  float gx, gy, gw, gh, sx, sy;
  video_game_rect(&gx, &gy, &gw, &gh, &sx, &sy);
  if (gw <= 0 || gh <= 0) return;
  unsigned alpha = 255;
  if (t > SHOW_MS) alpha = (unsigned)(255 * (SHOW_MS + FADE_MS - t) / FADE_MS);
  float w = ICON_W * sx, h = ICON_H * sy;
  video_draw_image(s_image, gx + gw - w - MARGIN * sx, gy + MARGIN * sy, w, h, 0xFFFFFF00u | alpha);
}

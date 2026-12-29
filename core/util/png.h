/* Grava uma imagem em PNG (capturas e testes). */
#ifndef MMX_CORE_UTIL_PNG_H
#define MMX_CORE_UTIL_PNG_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* rgba: w x h pixels em bytes R,G,B,A. O resultado vai para o stderr. */
bool png_write_rgba(const char *path, const void *rgba, int w, int h);

#ifdef __cplusplus
}
#endif

#endif

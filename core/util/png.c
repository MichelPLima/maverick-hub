/* PNG: ver png.h. Usa o stb_image_write que vem com o snesrecomp. */
#include "util/png.h"

#include <stdio.h>

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#ifdef _MSC_VER
#pragma warning(push, 0)
#pragma warning(disable : 4505)
#else
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "stb_image_write.h"
#ifdef _MSC_VER
#pragma warning(pop)
#endif

bool png_write_rgba(const char *path, const void *rgba, int w, int h) {
  bool ok = stbi_write_png(path, w, h, 4, rgba, w * 4) != 0;
  if (ok) fprintf(stderr, "captura: %s\n", path);
  else fprintf(stderr, "captura: falha ao gravar %s\n", path);
  return ok;
}

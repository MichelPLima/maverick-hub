/* Carregador das funções do OpenGL: ver gl.h. */
#define MMX_GL_NO_MACROS
#include "gl.h"

#include <stdio.h>

#define MMX_GL_DEFINE(ret, name, args) PFN_mmx_##name mmx_##name;
MMX_GL_FUNCS(MMX_GL_DEFINE)
#undef MMX_GL_DEFINE

bool gl_load(void *(*get_proc)(const char *name)) {
#define MMX_GL_LOAD(ret, name, args)                                                             \
  mmx_##name = (PFN_mmx_##name)get_proc(#name);                                                  \
  if (!mmx_##name) {                                                                             \
    fprintf(stderr, "gl: função %s não encontrada\n", #name);                                    \
    return false;                                                                                \
  }
  MMX_GL_FUNCS(MMX_GL_LOAD)
#undef MMX_GL_LOAD
  return true;
}

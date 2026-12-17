/*
 * Subconjunto do OpenGL usado pelo core, comum ao OpenGL 3.3 core (desktop)
 * e ao OpenGL ES 3.0 (Android). Tipos e constantes declarados aqui, sem os
 * headers do sistema; as funções são carregadas por gl_load com
 * SDL_GL_GetProcAddress.
 */
#ifndef MMX_CORE_GL_H
#define MMX_CORE_GL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef _WIN32
#define MMX_GLAPI __stdcall
#else
#define MMX_GLAPI
#endif

typedef unsigned int GLenum;
typedef unsigned int GLuint;
typedef int GLint;
typedef int GLsizei;
typedef unsigned char GLboolean;
typedef unsigned int GLbitfield;
typedef float GLfloat;
typedef char GLchar;
typedef unsigned char GLubyte;
typedef ptrdiff_t GLsizeiptr;
typedef ptrdiff_t GLintptr;

#define GL_FALSE 0
#define GL_TRUE 1
#define GL_NO_ERROR 0
#define GL_TRIANGLES 0x0004
#define GL_TRIANGLE_STRIP 0x0005
#define GL_SRC_ALPHA 0x0302
#define GL_ONE_MINUS_SRC_ALPHA 0x0303
#define GL_ONE 1
#define GL_BLEND 0x0BE2
#define GL_SCISSOR_TEST 0x0C11
#define GL_DEPTH_TEST 0x0B71
#define GL_CULL_FACE 0x0B44
#define GL_UNPACK_ALIGNMENT 0x0CF5
#define GL_PACK_ALIGNMENT 0x0D05
#define GL_UNPACK_ROW_LENGTH 0x0CF2
#define GL_TEXTURE_2D 0x0DE1
#define GL_UNSIGNED_BYTE 0x1401
#define GL_FLOAT 0x1406
#define GL_RGBA 0x1908
#define GL_RGBA8 0x8058
#define GL_RED 0x1903
#define GL_R8 0x8229
#define GL_RG 0x8227
#define GL_RG8 0x822B
#define GL_VENDOR 0x1F00
#define GL_RENDERER 0x1F01
#define GL_VERSION 0x1F02
#define GL_NEAREST 0x2600
#define GL_LINEAR 0x2601
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_COLOR_BUFFER_BIT 0x00004000
#define GL_TEXTURE0 0x84C0
#define GL_ARRAY_BUFFER 0x8892
#define GL_STREAM_DRAW 0x88E0
#define GL_STATIC_DRAW 0x88E4
#define GL_DYNAMIC_DRAW 0x88E8
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_VERTEX_SHADER 0x8B31
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_INFO_LOG_LENGTH 0x8B84
#define GL_FRAMEBUFFER 0x8D40
#define GL_COLOR_ATTACHMENT0 0x8CE0
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#define GL_FRAMEBUFFER_BINDING 0x8CA6
#define GL_ONE_MINUS_SRC_COLOR 0x0301
#define GL_TEXTURE1 0x84C1

#define MMX_GL_FUNCS(X)                                                                          \
  X(void, glGenTextures, (GLsizei n, GLuint *t))                                                 \
  X(void, glDeleteTextures, (GLsizei n, const GLuint *t))                                        \
  X(void, glBindTexture, (GLenum target, GLuint t))                                              \
  X(void, glTexParameteri, (GLenum target, GLenum pname, GLint param))                           \
  X(void, glTexImage2D,                                                                          \
    (GLenum target, GLint level, GLint ifmt, GLsizei w, GLsizei h, GLint border, GLenum fmt,     \
     GLenum type, const void *data))                                                             \
  X(void, glTexSubImage2D,                                                                       \
    (GLenum target, GLint level, GLint x, GLint y, GLsizei w, GLsizei h, GLenum fmt, GLenum type, \
     const void *data))                                                                          \
  X(void, glActiveTexture, (GLenum unit))                                                        \
  X(void, glPixelStorei, (GLenum pname, GLint param))                                            \
  X(void, glViewport, (GLint x, GLint y, GLsizei w, GLsizei h))                                  \
  X(void, glScissor, (GLint x, GLint y, GLsizei w, GLsizei h))                                   \
  X(void, glClearColor, (GLfloat r, GLfloat g, GLfloat b, GLfloat a))                            \
  X(void, glClear, (GLbitfield mask))                                                            \
  X(void, glEnable, (GLenum cap))                                                                \
  X(void, glDisable, (GLenum cap))                                                               \
  X(void, glBlendFunc, (GLenum s, GLenum d))                                                     \
  X(void, glDrawArrays, (GLenum mode, GLint first, GLsizei count))                               \
  X(GLenum, glGetError, (void))                                                                  \
  X(const GLubyte *, glGetString, (GLenum name))                                                 \
  X(void, glReadPixels,                                                                          \
    (GLint x, GLint y, GLsizei w, GLsizei h, GLenum fmt, GLenum type, void *data))               \
  X(GLuint, glCreateShader, (GLenum type))                                                       \
  X(void, glShaderSource, (GLuint s, GLsizei n, const GLchar *const *src, const GLint *len))     \
  X(void, glCompileShader, (GLuint s))                                                           \
  X(void, glGetShaderiv, (GLuint s, GLenum pname, GLint *p))                                     \
  X(void, glGetShaderInfoLog, (GLuint s, GLsizei max, GLsizei *len, GLchar *log))                \
  X(void, glDeleteShader, (GLuint s))                                                            \
  X(GLuint, glCreateProgram, (void))                                                             \
  X(void, glAttachShader, (GLuint p, GLuint s))                                                  \
  X(void, glBindAttribLocation, (GLuint p, GLuint index, const GLchar *name))                    \
  X(void, glLinkProgram, (GLuint p))                                                             \
  X(void, glGetProgramiv, (GLuint p, GLenum pname, GLint *v))                                    \
  X(void, glGetProgramInfoLog, (GLuint p, GLsizei max, GLsizei *len, GLchar *log))               \
  X(void, glDeleteProgram, (GLuint p))                                                           \
  X(void, glUseProgram, (GLuint p))                                                              \
  X(GLint, glGetUniformLocation, (GLuint p, const GLchar *name))                                 \
  X(void, glUniform1i, (GLint loc, GLint v))                                                     \
  X(void, glUniform1f, (GLint loc, GLfloat v))                                                   \
  X(void, glUniform2f, (GLint loc, GLfloat a, GLfloat b))                                        \
  X(void, glUniform4f, (GLint loc, GLfloat a, GLfloat b, GLfloat c, GLfloat d))                  \
  X(void, glUniform4fv, (GLint loc, GLsizei n, const GLfloat *v))                               \
  X(void, glGenVertexArrays, (GLsizei n, GLuint *a))                                             \
  X(void, glDeleteVertexArrays, (GLsizei n, const GLuint *a))                                    \
  X(void, glBindVertexArray, (GLuint a))                                                         \
  X(void, glGenBuffers, (GLsizei n, GLuint *b))                                                  \
  X(void, glDeleteBuffers, (GLsizei n, const GLuint *b))                                         \
  X(void, glBindBuffer, (GLenum target, GLuint b))                                               \
  X(void, glBufferData, (GLenum target, GLsizeiptr size, const void *data, GLenum usage))        \
  X(void, glBufferSubData, (GLenum target, GLintptr off, GLsizeiptr size, const void *data))     \
  X(void, glEnableVertexAttribArray, (GLuint index))                                             \
  X(void, glVertexAttribPointer,                                                                 \
    (GLuint index, GLint size, GLenum type, GLboolean norm, GLsizei stride, const void *ptr))    \
  X(void, glGenFramebuffers, (GLsizei n, GLuint *f))                                             \
  X(void, glDeleteFramebuffers, (GLsizei n, const GLuint *f))                                    \
  X(void, glBindFramebuffer, (GLenum target, GLuint f))                                          \
  X(void, glFramebufferTexture2D,                                                                \
    (GLenum target, GLenum attachment, GLenum textarget, GLuint tex, GLint level))               \
  X(GLenum, glCheckFramebufferStatus, (GLenum target))                                           \
  X(void, glGetIntegerv, (GLenum pname, GLint *v))

#define MMX_GL_DECLARE(ret, name, args)                                                          \
  typedef ret(MMX_GLAPI *PFN_mmx_##name) args;                                                   \
  extern PFN_mmx_##name mmx_##name;
MMX_GL_FUNCS(MMX_GL_DECLARE)
#undef MMX_GL_DECLARE

#ifndef MMX_GL_NO_MACROS
#define glGenTextures mmx_glGenTextures
#define glDeleteTextures mmx_glDeleteTextures
#define glBindTexture mmx_glBindTexture
#define glTexParameteri mmx_glTexParameteri
#define glTexImage2D mmx_glTexImage2D
#define glTexSubImage2D mmx_glTexSubImage2D
#define glActiveTexture mmx_glActiveTexture
#define glPixelStorei mmx_glPixelStorei
#define glViewport mmx_glViewport
#define glScissor mmx_glScissor
#define glClearColor mmx_glClearColor
#define glClear mmx_glClear
#define glEnable mmx_glEnable
#define glDisable mmx_glDisable
#define glBlendFunc mmx_glBlendFunc
#define glDrawArrays mmx_glDrawArrays
#define glGetError mmx_glGetError
#define glGetString mmx_glGetString
#define glReadPixels mmx_glReadPixels
#define glCreateShader mmx_glCreateShader
#define glShaderSource mmx_glShaderSource
#define glCompileShader mmx_glCompileShader
#define glGetShaderiv mmx_glGetShaderiv
#define glGetShaderInfoLog mmx_glGetShaderInfoLog
#define glDeleteShader mmx_glDeleteShader
#define glCreateProgram mmx_glCreateProgram
#define glAttachShader mmx_glAttachShader
#define glBindAttribLocation mmx_glBindAttribLocation
#define glLinkProgram mmx_glLinkProgram
#define glGetProgramiv mmx_glGetProgramiv
#define glGetProgramInfoLog mmx_glGetProgramInfoLog
#define glDeleteProgram mmx_glDeleteProgram
#define glUseProgram mmx_glUseProgram
#define glGetUniformLocation mmx_glGetUniformLocation
#define glUniform1i mmx_glUniform1i
#define glUniform1f mmx_glUniform1f
#define glUniform2f mmx_glUniform2f
#define glUniform4f mmx_glUniform4f
#define glUniform4fv mmx_glUniform4fv
#define glGenVertexArrays mmx_glGenVertexArrays
#define glDeleteVertexArrays mmx_glDeleteVertexArrays
#define glBindVertexArray mmx_glBindVertexArray
#define glGenBuffers mmx_glGenBuffers
#define glDeleteBuffers mmx_glDeleteBuffers
#define glBindBuffer mmx_glBindBuffer
#define glBufferData mmx_glBufferData
#define glBufferSubData mmx_glBufferSubData
#define glEnableVertexAttribArray mmx_glEnableVertexAttribArray
#define glVertexAttribPointer mmx_glVertexAttribPointer
#define glGenFramebuffers mmx_glGenFramebuffers
#define glDeleteFramebuffers mmx_glDeleteFramebuffers
#define glBindFramebuffer mmx_glBindFramebuffer
#define glFramebufferTexture2D mmx_glFramebufferTexture2D
#define glCheckFramebufferStatus mmx_glCheckFramebufferStatus
#define glGetIntegerv mmx_glGetIntegerv
#endif

/* Carrega as funções com o contexto atual. Devolve false e escreve o nome da
 * primeira que faltou no stderr. */
bool gl_load(void *(*get_proc)(const char *name));

#endif

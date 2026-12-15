/* Vídeo do hub: ver video.h. Os shaders são do projeto. */
#include "video.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "font.h"
#include "font_heavy.h"
#include "gl.h"

const char *const video_filter_names[] = {"nearest", "sharp", "scanlines", "crt", NULL};
const char *const video_aspect_names[] = {"square", "tv", "stretch", NULL};

/* ---- shaders ------------------------------------------------------------ */

static const char *k_vs =
    "in vec2 a_pos;\n"
    "in vec2 a_uv;\n"
    "in vec4 a_color;\n"
    "out vec2 v_uv;\n"
    "out vec4 v_color;\n"
    "uniform vec4 u_xform;\n"
    "void main() {\n"
    "  v_uv = a_uv;\n"
    "  v_color = a_color;\n"
    "  gl_Position = vec4(a_pos * u_xform.xy + u_xform.zw, 0.0, 1.0);\n"
    "}\n";

/* Camadas: textura (atlas das fontes, branco ou imagem) vezes a cor do
 * vértice. Os atlas guardam a cobertura (0 ou 255) nos quatro canais. */
static const char *k_fs_overlay =
    "in vec2 v_uv;\n"
    "in vec4 v_color;\n"
    "out vec4 o_color;\n"
    "uniform sampler2D u_tex;\n"
    "void main() { o_color = v_color * texture(u_tex, v_uv); }\n";

/* Comum aos filtros do jogo. u_src: tamanho da imagem em texels; u_out:
 * tamanho do destino em pixels da janela. */
static const char *k_fs_game_common =
    "in vec2 v_uv;\n"
    "out vec4 o_color;\n"
    "uniform sampler2D u_tex;\n"
    "uniform vec2 u_src;\n"
    "uniform vec2 u_out;\n"
    "uniform float u_curve;\n"
    "uniform float u_mask;\n"
    /* Amostra nítida: a cor do texel inteiro, interpolando só na faixa de um
     * pixel da janela em volta da borda entre dois texels (textura em LINEAR). */
    "vec3 sharp_sample(vec2 uv) {\n"
    "  vec2 t = uv * u_src;\n"
    "  vec2 s = max(u_out / u_src, vec2(1.0));\n"
    "  vec2 i = floor(t);\n"
    "  vec2 d = fract(t) - 0.5;\n"
    "  vec2 r = 0.5 - 0.5 / s;\n"
    "  vec2 g = (d - clamp(d, -r, r)) * s;\n"
    "  return texture(u_tex, (i + 0.5 + g) / u_src).rgb;\n"
    "}\n"
    /* Só a coluna nítida, linha exata (para as scanlines). */
    "vec3 row_sample(vec2 uv, float row) {\n"
    "  vec2 t = uv * u_src;\n"
    "  float s = max(u_out.x / u_src.x, 1.0);\n"
    "  float i = floor(t.x);\n"
    "  float d = fract(t.x) - 0.5;\n"
    "  float r = 0.5 - 0.5 / s;\n"
    "  float g = (d - clamp(d, -r, r)) * s;\n"
    "  return texture(u_tex, vec2((i + 0.5 + g) / u_src.x, (row + 0.5) / u_src.y)).rgb;\n"
    "}\n"
    "vec3 to_lin(vec3 c) { return c * c; }\n"
    "vec3 to_srgb(vec3 c) { return sqrt(max(c, vec3(0.0))); }\n"
    /* Feixe de uma linha de varredura: mais largo nas cores claras. */
    "vec3 beam(vec3 c, float dist) {\n"
    "  vec3 w = mix(vec3(0.28), vec3(0.46), c);\n"
    "  vec3 x = dist / w;\n"
    "  return c * exp(-x * x * 2.0);\n"
    "}\n"
    "vec3 scanlines(vec2 uv) {\n"
    "  float ty = uv.y * u_src.y - 0.5;\n"
    "  float row = floor(ty);\n"
    "  float f = ty - row;\n"
    "  vec3 a = to_lin(row_sample(uv, clamp(row, 0.0, u_src.y - 1.0)));\n"
    "  vec3 b = to_lin(row_sample(uv, clamp(row + 1.0, 0.0, u_src.y - 1.0)));\n"
    "  return beam(a, f) + beam(b, 1.0 - f);\n"
    "}\n";

static const char *k_fs_nearest =
    "void main() { o_color = vec4(texture(u_tex, v_uv).rgb, 1.0); }\n";

static const char *k_fs_sharp = "void main() { o_color = vec4(sharp_sample(v_uv), 1.0); }\n";

static const char *k_fs_scanlines =
    "void main() { o_color = vec4(to_srgb(scanlines(v_uv) * 1.35), 1.0); }\n";

/* CRT: curvatura opcional, linhas com feixe variável, máscara de abertura
 * (faixas RGB verticais) e vinheta leve. */
static const char *k_fs_crt =
    "vec2 curve(vec2 uv) {\n"
    "  vec2 c = uv * 2.0 - 1.0;\n"
    "  c *= 1.0 + u_curve * vec2(0.035, 0.05) * (c.yx * c.yx);\n"
    "  return c * 0.5 + 0.5;\n"
    "}\n"
    "void main() {\n"
    "  vec2 uv = curve(v_uv);\n"
    "  if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) { o_color = vec4(0.0, 0.0, 0.0, 1.0); return; }\n"
    "  vec3 c = scanlines(uv);\n"
    "  vec3 glow = to_lin(texture(u_tex, uv).rgb);\n"
    "  c = c * 1.45 + glow * 0.12;\n"
    "  float p = mod(floor(gl_FragCoord.x), 3.0);\n"
    "  vec3 m = p < 1.0 ? vec3(1.0, 0.72, 0.72) : p < 2.0 ? vec3(0.72, 1.0, 0.72) : vec3(0.72, 0.72, 1.0);\n"
    "  c *= mix(vec3(1.0), m * 1.18, u_mask);\n"
    "  vec2 e = uv * (1.0 - uv.yx);\n"
    "  float v = clamp(pow(e.x * e.y * 18.0, 0.18), 0.0, 1.0);\n"
    "  o_color = vec4(to_srgb(c * mix(1.0, v, u_curve)), 1.0);\n"
    "}\n";

typedef struct Program {
  GLuint id;
  GLint xform, tex, src, out, curve, mask;
} Program;

/* ---- estado ------------------------------------------------------------- */

typedef struct Vertex {
  float x, y, u, v;
  uint32_t color; /* bytes R,G,B,A */
} Vertex;

#define MAX_VERTS 65536

static struct {
  bool gles;
  VideoSettings set;
  Program game[VIDEO_FILTER_COUNT];
  Program overlay;
  GLuint vao, vbo;
  GLuint game_tex;
  int tex_w, tex_h;
  int img_w, img_h;
  uint32_t *pixels; /* cópia da última imagem (captura) */
  GLuint font_tex, white_tex;
  float font_u, font_v; /* tamanho de uma célula no atlas, em UV */
  int font_per_row;
  GLuint images[32]; /* video_image_create */
  int nimages;
  GLuint heavy_tex; /* fonte pesada (títulos) */
  float heavy_u, heavy_v;
  int heavy_per_row;
  int fb_w, fb_h;
  float gx, gy, gw, gh, gsx, gsy;
  Vertex *verts;
  int nverts;
  GLuint batch_tex;
} V;

static GLuint compile(GLenum type, const char *const *parts, int n) {
  const char *src[8];
  src[0] = V.gles ? "#version 300 es\nprecision highp float;\nprecision highp sampler2D;\n" : "#version 330 core\n";
  for (int i = 0; i < n; i++) src[1 + i] = parts[i];
  GLuint s = glCreateShader(type);
  glShaderSource(s, n + 1, src, NULL);
  glCompileShader(s);
  GLint ok = 0;
  glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[2048];
    glGetShaderInfoLog(s, sizeof(log), NULL, log);
    fprintf(stderr, "video: erro no shader:\n%s\n", log);
    glDeleteShader(s);
    return 0;
  }
  return s;
}

static bool link_program(Program *p, const char *const *fs_parts, int n) {
  GLuint vs = compile(GL_VERTEX_SHADER, &k_vs, 1);
  GLuint fs = compile(GL_FRAGMENT_SHADER, fs_parts, n);
  if (!vs || !fs) return false;
  p->id = glCreateProgram();
  glAttachShader(p->id, vs);
  glAttachShader(p->id, fs);
  glBindAttribLocation(p->id, 0, "a_pos");
  glBindAttribLocation(p->id, 1, "a_uv");
  glBindAttribLocation(p->id, 2, "a_color");
  glLinkProgram(p->id);
  glDeleteShader(vs);
  glDeleteShader(fs);
  GLint ok = 0;
  glGetProgramiv(p->id, GL_LINK_STATUS, &ok);
  if (!ok) {
    char log[2048];
    glGetProgramInfoLog(p->id, sizeof(log), NULL, log);
    fprintf(stderr, "video: erro ao ligar o programa:\n%s\n", log);
    return false;
  }
  p->xform = glGetUniformLocation(p->id, "u_xform");
  p->tex = glGetUniformLocation(p->id, "u_tex");
  p->src = glGetUniformLocation(p->id, "u_src");
  p->out = glGetUniformLocation(p->id, "u_out");
  p->curve = glGetUniformLocation(p->id, "u_curve");
  p->mask = glGetUniformLocation(p->id, "u_mask");
  return true;
}

static GLuint make_texture(int w, int h, GLint ifmt, GLenum fmt, const void *data, GLint filter) {
  GLuint t;
  glGenTextures(1, &t);
  glBindTexture(GL_TEXTURE_2D, t);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTexImage2D(GL_TEXTURE_2D, 0, ifmt, w, h, 0, fmt, GL_UNSIGNED_BYTE, data);
  return t;
}

bool video_init(bool gles) {
  memset(&V, 0, sizeof(V));
  V.gles = gles;
  const char *game_fs[VIDEO_FILTER_COUNT] = {k_fs_nearest, k_fs_sharp, k_fs_scanlines, k_fs_crt};
  for (int i = 0; i < VIDEO_FILTER_COUNT; i++) {
    const char *parts[2] = {k_fs_game_common, game_fs[i]};
    if (!link_program(&V.game[i], parts, 2)) return false;
  }
  if (!link_program(&V.overlay, &k_fs_overlay, 1)) return false;

  glGenVertexArrays(1, &V.vao);
  glBindVertexArray(V.vao);
  glGenBuffers(1, &V.vbo);
  glBindBuffer(GL_ARRAY_BUFFER, V.vbo);
  glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(MAX_VERTS * sizeof(Vertex)), NULL, GL_DYNAMIC_DRAW);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)0);
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)(2 * sizeof(float)));
  glEnableVertexAttribArray(2);
  glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex), (void *)(4 * sizeof(float)));
  V.verts = (Vertex *)malloc(MAX_VERTS * sizeof(Vertex));
  if (!V.verts) return false;

  uint8_t white[4] = {255, 255, 255, 255};
  V.white_tex = make_texture(1, 1, GL_RGBA8, GL_RGBA, white, GL_NEAREST);

  int atlas_w = 16 * FONT_CELL_W;
  V.font_per_row = 16;
  int rows = (font_slot_count() + 15) / 16;
  int atlas_h = rows * FONT_CELL_H;
  uint8_t *atlas = (uint8_t *)malloc((size_t)atlas_w * atlas_h);
  uint8_t *rgba = (uint8_t *)malloc((size_t)atlas_w * atlas_h * 4);
  if (!atlas || !rgba) {
    free(atlas);
    free(rgba);
    return false;
  }
  font_build(atlas, atlas_w);
  for (int i = 0; i < atlas_w * atlas_h; i++) memset(rgba + i * 4, atlas[i], 4);
  V.font_tex = make_texture(atlas_w, atlas_h, GL_RGBA8, GL_RGBA, rgba, GL_NEAREST);
  free(atlas);
  free(rgba);
  V.font_u = (float)FONT_CELL_W / (float)atlas_w;
  V.font_v = (float)FONT_CELL_H / (float)atlas_h;

  {
    int hw = 16 * HEAVY_CELL_W, hh = ((heavy_slot_count() + 15) / 16) * HEAVY_CELL_H;
    uint8_t *ha = (uint8_t *)malloc((size_t)hw * hh), *hrgba = (uint8_t *)malloc((size_t)hw * hh * 4);
    if (!ha || !hrgba) {
      free(ha);
      free(hrgba);
      return false;
    }
    heavy_build(ha, hw);
    for (int i = 0; i < hw * hh; i++) memset(hrgba + i * 4, ha[i], 4);
    V.heavy_tex = make_texture(hw, hh, GL_RGBA8, GL_RGBA, hrgba, GL_NEAREST);
    free(ha);
    free(hrgba);
    V.heavy_per_row = 16;
    V.heavy_u = (float)HEAVY_CELL_W / (float)hw;
    V.heavy_v = (float)HEAVY_CELL_H / (float)hh;
  }

  V.set.filter = VIDEO_FILTER_NEAREST;
  V.set.aspect = VIDEO_ASPECT_SQUARE;
  fprintf(stderr, "video: %s, %s\n", (const char *)glGetString(GL_RENDERER),
          (const char *)glGetString(GL_VERSION));
  return true;
}

void video_shutdown(void) {
  for (int i = 0; i < VIDEO_FILTER_COUNT; i++)
    if (V.game[i].id) glDeleteProgram(V.game[i].id);
  if (V.overlay.id) glDeleteProgram(V.overlay.id);
  if (V.game_tex) glDeleteTextures(1, &V.game_tex);
  if (V.font_tex) glDeleteTextures(1, &V.font_tex);
  if (V.heavy_tex) glDeleteTextures(1, &V.heavy_tex);
  if (V.nimages) glDeleteTextures(V.nimages, V.images);
  V.nimages = 0;
  if (V.white_tex) glDeleteTextures(1, &V.white_tex);
  if (V.vbo) glDeleteBuffers(1, &V.vbo);
  if (V.vao) glDeleteVertexArrays(1, &V.vao);
  free(V.verts);
  free(V.pixels);
  memset(&V, 0, sizeof(V));
}

void video_set_settings(const VideoSettings *s) { V.set = *s; }
const VideoSettings *video_settings(void) { return &V.set; }

void video_upload_game(const uint32_t *rgba, int w, int h, int pitch) {
  if (w <= 0 || h <= 0) return;
  /* A textura tem sempre o tamanho exato da imagem: os shaders contam com
   * UV de 0 a 1 sobre ela. A largura só muda ao ligar ou desligar o widescreen. */
  if (w != V.tex_w || h != V.tex_h || !V.game_tex) {
    if (V.game_tex) glDeleteTextures(1, &V.game_tex);
    V.tex_w = w;
    V.tex_h = h;
    V.game_tex = make_texture(V.tex_w, V.tex_h, GL_RGBA8, GL_RGBA, NULL, GL_NEAREST);
    free(V.pixels);
    V.pixels = (uint32_t *)malloc((size_t)V.tex_w * V.tex_h * 4);
  }
  V.img_w = w;
  V.img_h = h;
  if (V.pixels)
    for (int y = 0; y < h; y++) memcpy(V.pixels + (size_t)y * w, rgba + (size_t)y * pitch, (size_t)w * 4);
  glBindTexture(GL_TEXTURE_2D, V.game_tex);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
  glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, V.pixels ? V.pixels : rgba);
}

const uint32_t *video_game_pixels(int *w, int *h) {
  *w = V.img_w;
  *h = V.img_h;
  return V.pixels;
}

void video_game_rect(float *x, float *y, float *w, float *h, float *sx, float *sy) {
  if (x) *x = V.gx;
  if (y) *y = V.gy;
  if (w) *w = V.gw;
  if (h) *h = V.gh;
  if (sx) *sx = V.gsx;
  if (sy) *sy = V.gsy;
}

/* ---- lote das camadas --------------------------------------------------- */

static void set_xform(const Program *p) {
  glUniform4f(p->xform, 2.0f / (float)V.fb_w, -2.0f / (float)V.fb_h, -1.0f, 1.0f);
}

static void flush(void) {
  if (!V.nverts) return;
  glUseProgram(V.overlay.id);
  set_xform(&V.overlay);
  glUniform1i(V.overlay.tex, 0);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, V.batch_tex);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glBindVertexArray(V.vao);
  glBindBuffer(GL_ARRAY_BUFFER, V.vbo);
  glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)(V.nverts * sizeof(Vertex)), V.verts);
  glDrawArrays(GL_TRIANGLES, 0, V.nverts);
  glDisable(GL_BLEND);
  V.nverts = 0;
}

static uint32_t to_bytes(uint32_t rgba) {
  /* 0xRRGGBBAA -> bytes R,G,B,A na memória (little-endian: 0xAABBGGRR). */
  return ((rgba >> 24) & 0xFF) | (((rgba >> 16) & 0xFF) << 8) | (((rgba >> 8) & 0xFF) << 16) |
         ((rgba & 0xFF) << 24);
}

static void quad(GLuint tex, float x, float y, float w, float h, float u0, float v0, float u1, float v1,
                 uint32_t top, uint32_t bottom) {
  if (tex != V.batch_tex || V.nverts + 6 > MAX_VERTS) {
    flush();
    V.batch_tex = tex;
  }
  uint32_t ct = to_bytes(top), cb = to_bytes(bottom);
  Vertex q[6] = {
      {x, y, u0, v0, ct},     {x + w, y, u1, v0, ct},     {x, y + h, u0, v1, cb},
      {x + w, y, u1, v0, ct}, {x + w, y + h, u1, v1, cb}, {x, y + h, u0, v1, cb},
  };
  memcpy(V.verts + V.nverts, q, sizeof(q));
  V.nverts += 6;
}

void video_fill_rect(float x, float y, float w, float h, uint32_t rgba) {
  quad(V.white_tex, x, y, w, h, 0, 0, 1, 1, rgba, rgba);
}

void video_fill_rect_v(float x, float y, float w, float h, uint32_t top, uint32_t bottom) {
  quad(V.white_tex, x, y, w, h, 0, 0, 1, 1, top, bottom);
}

int video_image_create(const uint32_t *rgba, int w, int h) {
  if (V.nimages >= (int)(sizeof(V.images) / sizeof(V.images[0])) || w <= 0 || h <= 0) return -1;
  V.images[V.nimages] = make_texture(w, h, GL_RGBA8, GL_RGBA, rgba, GL_NEAREST);
  return V.nimages++;
}

void video_draw_image(int image, float x, float y, float w, float h, uint32_t tint) {
  if (image < 0 || image >= V.nimages) return;
  quad(V.images[image], x, y, w, h, 0, 0, 1, 1, tint, tint);
}

float video_font_height(float scale) { return FONT_LINE_H * scale; }

float video_text_width(float scale, const char *text) {
  float w = 0, best = 0;
  while (*text) {
    unsigned cp = font_next_codepoint(&text);
    if (cp == '\n') {
      if (w > best) best = w;
      w = 0;
      continue;
    }
    w += FONT_ADVANCE * scale;
  }
  return w > best ? w : best;
}

float video_draw_text(float x, float y, float scale, uint32_t rgba, const char *text) {
  float cx = x, best = 0;
  /* y é o topo do corpo das maiúsculas; a célula começa duas linhas acima. */
  float top = y - FONT_ACCENT_ROWS * scale;
  while (*text) {
    unsigned cp = font_next_codepoint(&text);
    if (cp == '\n') {
      if (cx - x > best) best = cx - x;
      cx = x;
      top += FONT_LINE_H * scale;
      continue;
    }
    if (cp != ' ') {
      int slot = font_slot(cp);
      float u0 = (float)(slot % V.font_per_row) * V.font_u;
      float v0 = (float)(slot / V.font_per_row) * V.font_v;
      quad(V.font_tex, cx, top, FONT_CELL_W * scale, FONT_CELL_H * scale, u0, v0, u0 + V.font_u,
           v0 + V.font_v, rgba, rgba);
    }
    cx += FONT_ADVANCE * scale;
  }
  return (cx - x > best ? cx - x : best);
}

static unsigned to_upper(unsigned cp) {
  if (cp >= 'a' && cp <= 'z') return cp - 32;
  if (cp >= 0xE0 && cp <= 0xFE && cp != 0xF7) return cp - 32;
  return cp;
}

/* Atlas de uma das fontes. */
typedef struct GlyphFont {
  GLuint tex;
  float u, v;
  int per_row, cell_w, cell_h, accent, body;
} GlyphFont;

static GlyphFont glyph_font(bool heavy) {
  GlyphFont f;
  if (heavy) {
    f.tex = V.heavy_tex;
    f.u = V.heavy_u;
    f.v = V.heavy_v;
    f.per_row = V.heavy_per_row;
    f.cell_w = HEAVY_CELL_W;
    f.cell_h = HEAVY_CELL_H;
    f.accent = HEAVY_ACCENT_ROWS;
    f.body = HEAVY_BODY_H;
  } else {
    f.tex = V.font_tex;
    f.u = V.font_u;
    f.v = V.font_v;
    f.per_row = V.font_per_row;
    f.cell_w = FONT_CELL_W;
    f.cell_h = FONT_CELL_H;
    f.accent = FONT_ACCENT_ROWS;
    f.body = 7;
  }
  return f;
}

/* Glifo de cp no estilo (-1 = nada a desenhar) e o avanço em pixels da fonte. */
static int glyph_lookup(const TextStyle *st, unsigned cp, int *adv) {
  int extra = st->bold ? 1 : 0;
  if (st->heavy) {
    if (cp == ' ') {
      *adv = HEAVY_SPACE + extra;
      return -1;
    }
    int slot = heavy_slot(to_upper(cp));
    if (slot < 0) slot = heavy_slot('?');
    *adv = heavy_width(slot) + 1 + extra;
    return slot;
  }
  *adv = FONT_ADVANCE + extra;
  if (cp == ' ') return -1;
  int slot = font_slot(cp);
  if (st->upper) {
    /* Sem a maiúscula na fonte (Ü, Ä), fica a minúscula. */
    int up = font_slot(to_upper(cp));
    if (up != font_slot('?')) slot = up;
  }
  return slot;
}

/* Um glifo inteiro numa cor só. */
static void glyph_flat(const GlyphFont *f, int slot, float x, float top, float scale, uint32_t rgba) {
  float u0 = (float)(slot % f->per_row) * f->u;
  float v0 = (float)(slot / f->per_row) * f->v;
  quad(f->tex, x, top, (float)f->cell_w * scale, (float)f->cell_h * scale, u0, v0, u0 + f->u, v0 + f->v, rgba, rgba);
}

/* Um glifo em faixas: acentos, metade de cima do corpo, metade de baixo,
 * descendente. */
static void glyph_bands(const GlyphFont *f, int slot, float x, float top, float scale, const uint32_t c[4]) {
  if (c[0] == c[1] && c[1] == c[2] && c[2] == c[3]) {
    glyph_flat(f, slot, x, top, scale, c[0]);
    return;
  }
  float u0 = (float)(slot % f->per_row) * f->u;
  float v0 = (float)(slot / f->per_row) * f->v;
  float row_v = f->v / (float)f->cell_h;
  float body = (float)f->accent, mid = body + (float)f->body * 0.5f, end = body + (float)f->body;
  float rows[5] = {0, body, mid, end, (float)f->cell_h};
  uint32_t ct[4] = {c[0], c[0], c[2], c[3]};
  uint32_t cb[4] = {c[0], c[1], c[3], c[3]};
  float w = (float)f->cell_w * scale;
  for (int i = 0; i < 4; i++) {
    float y0 = top + rows[i] * scale, y1 = top + rows[i + 1] * scale;
    quad(f->tex, x, y0, w, y1 - y0, u0, v0 + rows[i] * row_v, u0 + f->u, v0 + rows[i + 1] * row_v, ct[i], cb[i]);
  }
}

float video_text_cap_height(float scale, const TextStyle *st) { return (st->heavy ? HEAVY_BODY_H : 7) * scale; }

float video_text_width_styled(float scale, const TextStyle *st, const char *text) {
  float w = 0, best = 0;
  while (*text) {
    unsigned cp = font_next_codepoint(&text);
    if (cp == '\n') {
      if (w > best) best = w;
      w = 0;
      continue;
    }
    int adv;
    glyph_lookup(st, cp, &adv);
    w += (float)adv * scale;
  }
  /* O último avanço inclui a coluna livre depois do glifo. */
  return w > best ? w : best;
}

/* Uma camada do texto: deslocada de (dx, dy) pixels da fonte, numa cor só
 * (flat != 0) ou nas faixas do estilo. */
static float text_pass(float x, float y, float scale, const TextStyle *st, const char *text, float dx, float dy,
                       uint32_t flat) {
  GlyphFont f = glyph_font(st->heavy);
  float cx = x, best = 0;
  float top = y - (float)f.accent * scale;
  float line_h = st->heavy ? (float)(HEAVY_CELL_H) * scale : FONT_LINE_H * scale;
  while (*text) {
    unsigned cp = font_next_codepoint(&text);
    if (cp == '\n') {
      if (cx - x > best) best = cx - x;
      cx = x;
      top += line_h;
      continue;
    }
    int adv;
    int slot = glyph_lookup(st, cp, &adv);
    if (slot >= 0) {
      for (int b = 0; b <= (st->bold ? 1 : 0); b++) {
        float gx = cx + (dx + (float)b) * scale, gy = top + dy * scale;
        if (flat) glyph_flat(&f, slot, gx, gy, scale, flat);
        else glyph_bands(&f, slot, gx, gy, scale, st->stops);
      }
    }
    cx += (float)adv * scale;
  }
  return cx - x > best ? cx - x : best;
}

float video_draw_text_styled(float x, float y, float scale, const TextStyle *st, const char *text) {
  if (st->shadow) {
    /* A sombra leva o contorno junto, para não ficar colada à letra. */
    float o = st->outline ? 2.0f : 1.0f;
    text_pass(x, y, scale, st, text, o, o, st->shadow);
    if (st->outline) text_pass(x, y, scale, st, text, 1, 2, st->shadow);
  }
  if (st->outline) {
    static const float k[8][2] = {{-1, -1}, {0, -1}, {1, -1}, {-1, 0}, {1, 0}, {-1, 1}, {0, 1}, {1, 1}};
    for (int i = 0; i < 8; i++) text_pass(x, y, scale, st, text, k[i][0], k[i][1], st->outline);
  }
  return text_pass(x, y, scale, st, text, 0, 0, 0);
}

/* ---- quadro ------------------------------------------------------------- */

static void layout(void) {
  float iw = (float)V.img_w, ih = (float)V.img_h;
  float par = V.set.aspect == VIDEO_ASPECT_TV ? 8.0f / 7.0f : 1.0f;
  float fw = (float)V.fb_w, fh = (float)V.fb_h;
  if (V.set.aspect == VIDEO_ASPECT_STRETCH) {
    V.gx = 0;
    V.gy = 0;
    V.gw = fw;
    V.gh = fh;
  } else {
    float sy = fh / ih;
    float want_w = iw * par;
    if (want_w * sy > fw) sy = fw / want_w;
    if (V.set.integer_scale && sy >= 1.0f) sy = floorf(sy);
    V.gh = ih * sy;
    V.gw = want_w * sy;
    if (V.set.integer_scale && par == 1.0f) V.gw = iw * sy;
    V.gx = floorf((fw - V.gw) * 0.5f);
    V.gy = floorf((fh - V.gh) * 0.5f);
  }
  V.gsx = V.gw / iw;
  V.gsy = V.gh / ih;
}

void video_begin(int fb_w, int fb_h) {
  V.fb_w = fb_w > 0 ? fb_w : 1;
  V.fb_h = fb_h > 0 ? fb_h : 1;
  V.nverts = 0;
  glViewport(0, 0, V.fb_w, V.fb_h);
  glDisable(GL_SCISSOR_TEST);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glClearColor(0, 0, 0, 1);
  glClear(GL_COLOR_BUFFER_BIT);
  if (!V.game_tex || !V.img_w) return;
  layout();

  const Program *p = &V.game[V.set.filter];
  glUseProgram(p->id);
  set_xform(p);
  glUniform1i(p->tex, 0);
  glUniform2f(p->src, (float)V.img_w, (float)V.img_h);
  glUniform2f(p->out, V.gw, V.gh);
  if (p->curve >= 0) glUniform1f(p->curve, V.set.curvature ? 1.0f : 0.0f);
  /* A máscara de abertura só faz sentido com uns 3 pixels da janela por
   * pixel do jogo; abaixo disso vira moiré. */
  if (p->mask >= 0) glUniform1f(p->mask, V.gsx >= 3.0f ? 1.0f : 0.0f);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, V.game_tex);
  GLint filter = V.set.filter == VIDEO_FILTER_NEAREST ? GL_NEAREST : GL_LINEAR;
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);

  float u1 = 1.0f, v1 = 1.0f;
  Vertex q[6] = {
      {V.gx, V.gy, 0, 0, 0xFFFFFFFF},          {V.gx + V.gw, V.gy, u1, 0, 0xFFFFFFFF},
      {V.gx, V.gy + V.gh, 0, v1, 0xFFFFFFFF},  {V.gx + V.gw, V.gy, u1, 0, 0xFFFFFFFF},
      {V.gx + V.gw, V.gy + V.gh, u1, v1, 0xFFFFFFFF}, {V.gx, V.gy + V.gh, 0, v1, 0xFFFFFFFF},
  };
  glBindVertexArray(V.vao);
  glBindBuffer(GL_ARRAY_BUFFER, V.vbo);
  glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(q), q);
  glDrawArrays(GL_TRIANGLES, 0, 6);
}

void video_end(void) { flush(); }

bool video_read_screen(uint8_t *rgba, int fb_w, int fb_h) {
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glReadPixels(0, 0, fb_w, fb_h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
  if (glGetError() != GL_NO_ERROR) return false;
  /* O OpenGL lê de baixo para cima. */
  size_t row = (size_t)fb_w * 4;
  uint8_t *tmp = (uint8_t *)malloc(row);
  if (!tmp) return false;
  for (int y = 0; y < fb_h / 2; y++) {
    uint8_t *a = rgba + (size_t)y * row, *b = rgba + (size_t)(fb_h - 1 - y) * row;
    memcpy(tmp, a, row);
    memcpy(a, b, row);
    memcpy(b, tmp, row);
  }
  free(tmp);
  for (int i = 0; i < fb_w * fb_h; i++) rgba[i * 4 + 3] = 255;
  return true;
}

/* Vídeo do hub: ver video.h. Os shaders são do projeto. */
#include "video.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "font.h"
#include "font_heavy.h"
#include "gl.h"

const char *const video_filter_names[] = {"nearest", "sharp", "scanlines", "crt", "smooth", NULL};
const char *const video_aspect_names[] = {"square", "tv", "stretch", NULL};
const char *const video_color_names[] = {"original", "tv", "vivid", NULL};

/* Ajuste de cor de cada VideoColor: gama, saturação, contraste. TV: meios-tons
 * mais escuros, como num CRT (gama ~2,5 contra os 2,2 de um monitor), e um
 * pouco mais de saturação; Vivo: saturação e contraste maiores. */
static const float k_grade[VIDEO_COLOR_COUNT][3] = {
    {1.0f, 1.0f, 1.0f},
    {1.15f, 1.08f, 1.0f},
    {1.0f, 1.3f, 1.06f},
};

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

/* Comum aos filtros do jogo. u_src: tamanho da imagem em pixels do jogo; u_out:
 * tamanho do destino em pixels da janela. u_texels: tamanho da textura, u_src
 * vezes u_sub, que é 2 com video_upload_detail e 1 no resto. */
static const char *k_fs_game_common =
    "in vec2 v_uv;\n"
    "out vec4 o_color;\n"
    "uniform sampler2D u_tex;\n"
    "uniform vec2 u_src;\n"
    "uniform vec2 u_texels;\n"
    "uniform float u_sub;\n"
    "uniform vec2 u_out;\n"
    "uniform float u_curve;\n"
    "uniform float u_mask;\n"
    "uniform vec4 u_grade;\n"
    /* Ajuste de cor (VideoColor): gama, saturação e contraste. */
    "vec3 grade(vec3 c) {\n"
    "  c = pow(max(c, vec3(0.0)), vec3(u_grade.x));\n"
    "  float l = dot(c, vec3(0.299, 0.587, 0.114));\n"
    "  c = mix(vec3(l), c, u_grade.y);\n"
    "  return clamp((c - 0.5) * u_grade.z + 0.5, 0.0, 1.0);\n"
    "}\n"
    "vec3 tex_rgb(vec2 uv) { return grade(texture(u_tex, uv).rgb); }\n"
    /* Amostra nítida: a cor do texel inteiro, interpolando só na faixa de um
     * pixel da janela em volta da borda entre dois texels (textura em LINEAR). */
    "vec3 sharp_sample(vec2 uv) {\n"
    "  vec2 t = uv * u_texels;\n"
    "  vec2 s = max(u_out / u_texels, vec2(1.0));\n"
    "  vec2 i = floor(t);\n"
    "  vec2 d = fract(t) - 0.5;\n"
    "  vec2 r = 0.5 - 0.5 / s;\n"
    "  vec2 g = (d - clamp(d, -r, r)) * s;\n"
    "  return tex_rgb((i + 0.5 + g) / u_texels);\n"
    "}\n"
    /* Só a coluna nítida, linha exata (para as scanlines). As linhas são as do
     * jogo: com u_sub 2, o meio da linha é a média das duas metades. */
    "vec3 row_sample(vec2 uv, float row) {\n"
    "  vec2 t = uv * u_texels;\n"
    "  float s = max(u_out.x / u_texels.x, 1.0);\n"
    "  float i = floor(t.x);\n"
    "  float d = fract(t.x) - 0.5;\n"
    "  float r = 0.5 - 0.5 / s;\n"
    "  float g = (d - clamp(d, -r, r)) * s;\n"
    "  return tex_rgb(vec2((i + 0.5 + g) / u_texels.x, (row + 0.5) / u_src.y));\n"
    "}\n"
    /* A imagem interpolada de pixel em pixel do jogo. */
    "vec3 soft_sample(vec2 uv) {\n"
    "  if (u_sub < 1.5) return tex_rgb(uv);\n"
    "  vec2 d = 0.5 / u_texels;\n"
    "  vec3 c = texture(u_tex, uv - d).rgb + texture(u_tex, uv + d).rgb;\n"
    "  c += texture(u_tex, uv + vec2(d.x, -d.y)).rgb + texture(u_tex, uv + vec2(-d.x, d.y)).rgb;\n"
    "  return grade(c * 0.25);\n"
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
    "void main() { o_color = vec4(tex_rgb(v_uv), 1.0); }\n";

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
    "  vec3 glow = to_lin(soft_sample(uv));\n"
    "  c = c * 1.45 + glow * 0.12;\n"
    "  float p = mod(floor(gl_FragCoord.x), 3.0);\n"
    "  vec3 m = p < 1.0 ? vec3(1.0, 0.72, 0.72) : p < 2.0 ? vec3(0.72, 1.0, 0.72) : vec3(0.72, 0.72, 1.0);\n"
    "  c *= mix(vec3(1.0), m * 1.18, u_mask);\n"
    "  vec2 e = uv * (1.0 - uv.yx);\n"
    "  float v = clamp(pow(e.x * e.y * 18.0, 0.18), 0.0, 1.0);\n"
    "  o_color = vec4(to_srgb(c * mix(1.0, v, u_curve)), 1.0);\n"
    "}\n";

/* Suavizado: os degraus de pixel viram diagonais de 45 graus. Para cada
 * ponto da tela, o texel P em que ele cai e o canto de P mais perto (direção
 * s). Os dois vizinhos do lado desse canto, H (na horizontal) e V (na
 * vertical), decidem: se têm a mesma cor, diferente da de P, e cada um é
 * diferente do vizinho do lado oposto ao outro (Ho, Vo), o canto de P é
 * cortado por uma reta de 45 graus que passa no meio das duas bordas, e o
 * triângulo do canto fica com a cor de H e V. A condição dos opostos guarda
 * as linhas finas e as pontas de linhas retas (a regra é a do EPX/Scale2x,
 * aqui com a escala livre). "Mesma cor" é a distância em YUV abaixo de um
 * limiar, para tons quase iguais do mesmo desenho contarem juntos. A reta tem
 * a borda suavizada na largura de um pixel da tela; fora do corte vale a
 * amostra nítida. Com u_sub 2, o alfa diz se o pixel do jogo que está ali
 * começa numa metade (ph), e os vizinhos são lidos na metade encostada nele. */
static const char *k_fs_smooth =
    "vec3 texel(vec2 i) { return tex_rgb((clamp(i, vec2(0.0), u_src - 1.0) + 0.5) / u_src); }\n"
    "float cdist(vec3 a, vec3 b) {\n"
    "  vec3 d = a - b;\n"
    "  float y = dot(d, vec3(0.299, 0.587, 0.114));\n"
    "  float u = dot(d, vec3(-0.169, -0.331, 0.5));\n"
    "  float v = dot(d, vec3(0.5, -0.419, -0.081));\n"
    "  return abs(y) + 0.5 * (abs(u) + abs(v));\n"
    "}\n"
    "bool same(vec3 a, vec3 b) { return cdist(a, b) < 0.08; }\n"
    "vec3 half_texel(vec2 x) { return tex_rgb((clamp(x, vec2(0.0), u_texels - 1.0) + 0.5) / u_texels); }\n"
    "void main() {\n"
    "  vec2 x = floor(v_uv * u_texels), ph = vec2(0.0);\n"
    "  if (u_sub > 1.5) {\n"
    "    int a = 255 - int(texture(u_tex, (x + 0.5) / u_texels).a * 255.0 + 0.5);\n"
    "    ph = 0.5 * vec2(float(a & 1), float((a >> 1) & 1));\n"
    "  }\n"
    "  vec2 t = v_uv * u_src - ph;\n"
    "  vec2 i = floor(t);\n"
    "  vec2 f = t - i - 0.5;\n"
    "  vec2 s = vec2(f.x < 0.0 ? -1.0 : 1.0, f.y < 0.0 ? -1.0 : 1.0);\n"
    "  vec3 c = sharp_sample(v_uv);\n"
    "  vec3 p, h, v, ho, vo;\n"
    "  if (u_sub > 1.5) {\n"
    "    vec2 q = 2.0 * (i + ph) + step(vec2(0.0), s);\n" /* a metade de P no canto */
    "    p = half_texel(x);\n"
    "    h = half_texel(vec2(q.x + s.x, x.y));\n"
    "    v = half_texel(vec2(x.x, q.y + s.y));\n"
    "    ho = half_texel(vec2(x.x, q.y - 2.0 * s.y));\n"
    "    vo = half_texel(vec2(q.x - 2.0 * s.x, x.y));\n"
    "  } else {\n"
    "    p = texel(i);\n"
    "    h = texel(i + vec2(s.x, 0.0));\n"
    "    v = texel(i + vec2(0.0, s.y));\n"
    "    ho = texel(i + vec2(0.0, -s.y));\n"
    "    vo = texel(i + vec2(-s.x, 0.0));\n"
    "  }\n"
    "  if (same(h, v) && !same(p, h) && !same(h, ho) && !same(v, vo)) {\n"
    /* distância à reta (texels, na diagonal) vezes pixels da tela por texel */
    "    float k = max(u_out.x / u_src.x, 1.0);\n"
    "    float a = clamp((dot(s, f) - 0.5) * 0.7071 * k + 0.5, 0.0, 1.0);\n"
    "    c = mix(c, mix(h, v, 0.5), a);\n"
    "  }\n"
    "  o_color = vec4(c, 1.0);\n"
    "}\n";

/* Brilho (video_upload_glow). Extração: a cor do jogo vezes a máscara, numa
 * textura do tamanho da imagem (pixels exatos, por isso texelFetch). Com
 * u_gain.x = 1, os pixels com alfa em u_mask (video_upload_glow_color) usam a
 * cor de lá no lugar da do jogo. */
static const char *k_fs_glow_extract =
    "out vec4 o_color;\n"
    "uniform sampler2D u_tex;\n"
    "uniform sampler2D u_tex2;\n"
    "uniform sampler2D u_mask;\n"
    "uniform vec4 u_gain;\n"
    "void main() {\n"
    "  ivec2 p = ivec2(gl_FragCoord.xy);\n"
    "  vec3 c = texelFetch(u_tex, p, 0).rgb;\n"
    "  if (u_gain.x > 0.5) {\n"
    "    vec4 g = texelFetch(u_mask, p, 0);\n"
    "    c = mix(c, g.rgb, g.a);\n"
    "  }\n"
    "  o_color = vec4(c * texelFetch(u_tex2, p, 0).r, 1.0);\n"
    "}\n";

/* Desfoque gaussiano numa direção. u_size: tamanho do destino; a origem é
 * lida em LINEAR (no destino de meia resolução, isso já faz a média 2x2). */
static const char *k_fs_glow_blur =
    "out vec4 o_color;\n"
    "uniform sampler2D u_tex;\n"
    "uniform vec2 u_size;\n"
    "uniform vec2 u_dir;\n"
    "uniform float u_sigma;\n"
    "void main() {\n"
    "  vec2 uv = gl_FragCoord.xy / u_size;\n"
    "  vec2 st = u_dir / u_size;\n"
    "  vec3 acc = vec3(0.0);\n"
    "  float ws = 0.0;\n"
    "  for (int i = -12; i <= 12; i++) {\n"
    "    float f = float(i);\n"
    "    float w = exp(-f * f / (2.0 * u_sigma * u_sigma));\n"
    "    acc += texture(u_tex, uv + st * f).rgb * w;\n"
    "    ws += w;\n"
    "  }\n"
    "  o_color = vec4(acc / ws, 1.0);\n"
    "}\n";

/* Composição por cima do jogo, no retângulo dele: os dois halos somados; em
 * cima do próprio sprite o halo é menor, para não apagar o desenho. Mistura
 * "tela" (GL_ONE, GL_ONE_MINUS_SRC_COLOR). A curvatura é a do CRT. */
static const char *k_fs_glow_composite =
    "in vec2 v_uv;\n"
    "out vec4 o_color;\n"
    "uniform sampler2D u_tex;\n"
    "uniform sampler2D u_tex2;\n"
    "uniform sampler2D u_mask;\n"
    "uniform float u_curve;\n"
    "uniform vec4 u_gain;\n"
    "void main() {\n"
    "  vec2 uv = v_uv;\n"
    "  if (u_curve > 0.0) {\n"
    "    vec2 c = uv * 2.0 - 1.0;\n"
    "    c *= 1.0 + vec2(0.035, 0.05) * (c.yx * c.yx);\n"
    "    uv = c * 0.5 + 0.5;\n"
    "    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) { o_color = vec4(0.0); return; }\n"
    "  }\n"
    "  vec3 g = texture(u_tex, uv).rgb * u_gain.x + texture(u_tex2, uv).rgb * u_gain.y;\n"
    "  g *= mix(1.0, u_gain.w, texture(u_mask, uv).r) * u_gain.z;\n"
    "  o_color = vec4(g, 1.0);\n"
    "}\n";

/* Mancha de luz (rastro): v_uv em raios a partir do centro, cor do vértice
 * com a força no alfa. Mesma mistura da composição. */
static const char *k_fs_glow_spot =
    "in vec2 v_uv;\n"
    "in vec4 v_color;\n"
    "out vec4 o_color;\n"
    "void main() { o_color = vec4(v_color.rgb * v_color.a * exp(-dot(v_uv, v_uv)), 1.0); }\n";

/* Luz no cenário (video_upload_light): a imagem do jogo com as luzes, numa
 * textura do tamanho dela, que os filtros leem no lugar da original. u_tex2:
 * códigos das camadas; u_mask: peso de cada código (256 x 1); u_lpos: x, y,
 * 1/raio², força; u_lcol: cor. A luz soma ao pixel a própria cor vezes a luz
 * (o que já é claro fica mais claro) e um pouco da cor da luz (o escuro
 * também acende); o resultado é comprimido perto do branco para não lavar.
 * u_emit: luz de área do cenário que brilha (a imagem emissiva desfocada, em
 * um quarto da resolução), vezes u_sigma; u_size: tamanho da imagem.
 * Profundidade (VideoDepth): o canal G de u_mask é o peso do fundo distante
 * de cada código; u_depth: cor da névoa e 1 ligado. O desfoque é um binomial
 * 3x3 que só soma vizinhos do fundo; depois tira 35% da saturação e leva 22%
 * para a névoa.
 * Sombra (VideoShadow): B de u_mask são os bits VIDEO_CAST_* de quem
 * projeta, A quem recebe. u_shadow[s]: posição e raio da fonte; u_sparam:
 * depth, pés do principal, quantas fontes, dark. Para cada fonte, cinco
 * amostras pelo disco dela: o ponto em que o raio do pixel até a amostra
 * cruza o plano dos personagens (p + (L - p) x depth) está num pixel que
 * projeta? A visibilidade multiplica as luzes daquela fonte (u_lcol[i].w =
 * fonte + 1), e a luz bloqueada que chegaria ao pixel escurece o desenho
 * (x dark, até 70%). u_sub: 2 com video_upload_detail; a textura e os mapas têm
 * o dobro do tamanho, e o que vale para a luz é o centro do pixel do jogo. */
static const char *k_fs_light =
    "out vec4 o_color;\n"
    "uniform sampler2D u_tex;\n"
    "uniform sampler2D u_tex2;\n"
    "uniform sampler2D u_mask;\n"
    "uniform vec4 u_lpos[16];\n"
    "uniform vec4 u_lcol[16];\n"
    "uniform vec4 u_gain;\n"
    "uniform sampler2D u_emit;\n"
    "uniform vec2 u_size;\n"
    "uniform float u_sigma;\n"
    "uniform vec4 u_depth;\n"
    "uniform vec4 u_shadow[4];\n"
    "uniform vec4 u_sparam;\n"
    "uniform sampler2D u_colors;\n"
    "uniform sampler2D u_pal;\n"
    "uniform vec4 u_reveal;\n"
    "uniform int u_rmask;\n"
    "uniform float u_sub;\n"
    "vec4 lut_at(ivec2 q) {\n"
    "  int code = int(texelFetch(u_tex2, q, 0).r * 255.0 + 0.5);\n"
    "  return texelFetch(u_mask, ivec2(code, 0), 0);\n"
    "}\n"
    "void main() {\n"
    "  ivec2 p = ivec2(gl_FragCoord.xy);\n"
    "  int sub = int(u_sub + 0.5);\n"
    "  vec4 px = texelFetch(u_tex, p, 0);\n"
    "  vec3 c = px.rgb;\n"
    "  vec4 lut = lut_at(p);\n"
    "  float w = lut.r * u_gain.x;\n"
    "  float dw = lut.g * u_depth.w;\n"
    "  if (dw > 0.0) {\n"
    "    ivec2 mx = ivec2(u_size) * sub - 1;\n"
    "    vec3 s = c * 4.0;\n"
    "    float ws = 4.0;\n"
    "    for (int j = -1; j <= 1; j++)\n"
    "      for (int i = -1; i <= 1; i++) {\n"
    "        if (i == 0 && j == 0) continue;\n"
    "        ivec2 q = clamp(p + ivec2(i, j) * sub, ivec2(0), mx);\n"
    "        if (lut_at(q).g <= 0.0) continue;\n"
    "        float k = (i == 0 || j == 0) ? 2.0 : 1.0;\n"
    "        s += texelFetch(u_tex, q, 0).rgb * k;\n"
    "        ws += k;\n"
    "      }\n"
    "    vec3 b = s / ws;\n"
    "    float l = dot(b, vec3(0.299, 0.587, 0.114));\n"
    "    vec3 d = mix(mix(b, vec3(l), 0.35), u_depth.rgb, 0.22);\n"
    "    c = mix(c, d, dw);\n"
    "  }\n"
    "  vec2 q = vec2(p) + 0.5;\n"
    "  if (sub > 1) {\n"
    "    int a = 255 - int(px.a * 255.0 + 0.5);\n"
    "    vec2 ph = vec2(float(a & 1), float((a >> 1) & 1));\n"
    "    q = floor((vec2(p) - ph) * 0.5) + 0.5 * ph + 0.5;\n"
    "  }\n"
    "  vec4 vis = vec4(1.0);\n"
    "  int sn = int(u_sparam.z + 0.5);\n"
    "  if (sn > 0 && lut.a > 0.0) {\n"
    "    ivec2 mx = ivec2(u_size) * sub - 1;\n"
    "    vec2 off[5] = vec2[5](vec2(0.0), vec2(1.0, 0.0), vec2(-1.0, 0.0), vec2(0.0, 1.0), vec2(0.0, -1.0));\n"
    "    for (int s = 0; s < 4; s++) {\n"
    "      if (s >= sn) break;\n"
    "      vec4 src = u_shadow[s];\n"
    "      bool main_ok = q.y <= u_sparam.y;\n"
    "      int skip = 4 << s;\n"
    "      float cov = 0.0;\n"
    "      for (int k = 0; k < 5; k++) {\n"
    "        vec2 lk = src.xy + off[k] * src.z;\n"
    "        vec2 o = q + (lk - q) * u_sparam.x;\n"
    "        if (distance(o, src.xy) < src.z) continue;\n"
    "        int b = int(lut_at(clamp(ivec2(floor(o * u_sub)), ivec2(0), mx)).b * 255.0 + 0.5);\n"
    "        if ((b & skip) != 0) continue;\n"
    "        if ((b & 2) != 0) cov += main_ok ? 1.0 : 0.0;\n"
    "        else if ((b & 1) != 0) cov += 1.0;\n"
    "      }\n"
    "      vis[s] = 1.0 - cov * 0.2 * lut.a;\n"
    "    }\n"
    "  }\n"
    "  vec3 l = vec3(0.0);\n"
    "  float occ = 0.0;\n"
    "  int n = int(u_gain.y);\n"
    "  for (int i = 0; i < 16; i++) {\n"
    "    if (i >= n) break;\n"
    "    vec2 d = q - u_lpos[i].xy;\n"
    "    float f = max(1.0 - dot(d, d) * u_lpos[i].z, 0.0);\n"
    "    int si = int(u_lcol[i].w + 0.5);\n"
    "    float v = si > 0 ? vis[si - 1] : 1.0;\n"
    "    float e = f * f * u_lpos[i].w;\n"
    "    l += u_lcol[i].rgb * (e * v);\n"
    "    occ += e * (1.0 - v);\n"
    "  }\n"
    "  c *= 1.0 - min(occ * u_sparam.w, 0.7);\n"
    "  l += texture(u_emit, q / u_size).rgb * u_sigma;\n"
    "  l *= w;\n"
    "  if (u_reveal.w > 0.0) {\n"
    "    int code = int(texelFetch(u_tex2, p, 0).r * 255.0 + 0.5);\n"
    "    int ly = code & 63;\n"
    "    float r = clamp(dot(l, vec3(0.333)) * u_reveal.w, 0.0, 1.0);\n"
    "    if (code < 128 && ly <= 4 && ((u_rmask >> ly) & 1) != 0 && r > 0.0) {\n"
    "      int idx = int(texelFetch(u_colors, p, 0).r * 255.0 + 0.5);\n"
    "      vec3 o = texelFetch(u_pal, ivec2(idx, 0), 0).rgb;\n"
    "      c += max(o - u_reveal.rgb * (1.0 - r), 0.0) - max(o - u_reveal.rgb, 0.0);\n"
    "    }\n"
    "  }\n"
    "  vec3 add = (c * u_gain.z + u_gain.w) * l;\n"
    "  o_color = vec4(c + add * (1.0 - c * 0.6), px.a);\n"
    "}\n";

typedef struct Program {
  GLuint id;
  GLint xform, tex, src, out, curve, mask;
  GLint tex2, size, dir, sigma, gain; /* brilho */
  GLint grade;
  GLint lpos, lcol, emit, depth; /* luz */
  GLint colors, pal, reveal, rmask; /* escuro revelado */
  GLint shadow, sparam;            /* sombra */
  GLint texels, sub;               /* video_upload_detail */
} Program;

/* Textura com framebuffer, para as passadas do brilho. */
typedef struct Target {
  GLuint tex, fbo;
  int w, h;
} Target;

#define GLOW_MAX_SPOTS 1024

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
  /* a imagem com o dobro da resolução e os mapas dela (video_upload_detail) */
  GLuint detail_tex, detail_layers_tex, detail_colors_tex;
  int detail_w, detail_h;
  bool detail, detail_layers, detail_colors; /* o que veio com a última imagem */
  uint32_t *pixels; /* cópia da última imagem (captura) */
  GLuint font_tex, white_tex;
  float font_u, font_v; /* tamanho de uma célula no atlas, em UV */
  int font_per_row;
  GLuint images[96]; /* video_image_create */
  int nimages;
  GLuint heavy_tex; /* fonte pesada (títulos) */
  float heavy_u, heavy_v;
  int heavy_per_row;
  /* brilho */
  Program glow_extract, glow_blur, glow_composite, glow_spot;
  float glow_strength;
  GLuint glow_mask_tex;
  int glow_mask_w, glow_mask_h;
  bool glow_valid; /* a máscara é da imagem enviada por último */
  GLuint glow_color_tex; /* cores no lugar das do jogo (video_upload_glow_color) */
  int glow_color_w, glow_color_h;
  bool glow_color_valid;
  Target glow_e, glow_t, glow_b1, glow_h, glow_b2;
  /* luz no cenário */
  Program light;
  GLuint light_layers_tex, light_lut_tex;
  GLuint reveal_colors_tex, reveal_pal_tex; /* escuro revelado */
  int reveal_w, reveal_h;
  bool reveal_pending; /* video_upload_reveal pediu para a próxima imagem */
  bool reveal_on;      /* vale para a imagem enviada */
  const uint8_t *reveal_colors;
  int reveal_pitch;
  uint8_t reveal_palette[256 * 4];
  float reveal[4];
  int reveal_mask;
  int light_w, light_h;
  bool light_valid; /* mapa e luzes da imagem enviada por último */
  float light_pos[VIDEO_MAX_LIGHTS * 4], light_col[VIDEO_MAX_LIGHTS * 4];
  int light_n;
  float light_strength;
  float light_depth[4]; /* névoa (rgb) e 1 com a profundidade ligada */
  float light_shadow[4 * VIDEO_MAX_SHADOWS]; /* x, y, raio da fonte */
  float light_sparam[4];                      /* depth, pés do principal, fontes, dark */
  Target light_t, light_t2; /* t2: da imagem com o dobro da resolução */
  GLuint light_emit_tex; /* máscara do que ilumina em volta (cenário que brilha) */
  bool light_emit_valid;
  Target light_e, light_h1, light_h2, light_q1, light_q2;
  struct {
    float x, y, r;
    uint32_t rgba;
  } spots[GLOW_MAX_SPOTS];
  int nspots;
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
  p->tex2 = glGetUniformLocation(p->id, "u_tex2");
  p->size = glGetUniformLocation(p->id, "u_size");
  p->dir = glGetUniformLocation(p->id, "u_dir");
  p->sigma = glGetUniformLocation(p->id, "u_sigma");
  p->gain = glGetUniformLocation(p->id, "u_gain");
  p->grade = glGetUniformLocation(p->id, "u_grade");
  p->lpos = glGetUniformLocation(p->id, "u_lpos");
  p->lcol = glGetUniformLocation(p->id, "u_lcol");
  p->emit = glGetUniformLocation(p->id, "u_emit");
  p->depth = glGetUniformLocation(p->id, "u_depth");
  p->colors = glGetUniformLocation(p->id, "u_colors");
  p->pal = glGetUniformLocation(p->id, "u_pal");
  p->reveal = glGetUniformLocation(p->id, "u_reveal");
  p->rmask = glGetUniformLocation(p->id, "u_rmask");
  p->shadow = glGetUniformLocation(p->id, "u_shadow");
  p->sparam = glGetUniformLocation(p->id, "u_sparam");
  p->texels = glGetUniformLocation(p->id, "u_texels");
  p->sub = glGetUniformLocation(p->id, "u_sub");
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
  const char *game_fs[VIDEO_FILTER_COUNT] = {k_fs_nearest, k_fs_sharp, k_fs_scanlines, k_fs_crt, k_fs_smooth};
  for (int i = 0; i < VIDEO_FILTER_COUNT; i++) {
    const char *parts[2] = {k_fs_game_common, game_fs[i]};
    if (!link_program(&V.game[i], parts, 2)) return false;
  }
  if (!link_program(&V.overlay, &k_fs_overlay, 1)) return false;
  /* O brilho é opcional: sem os programas dele, o resto funciona. */
  if (!link_program(&V.glow_extract, &k_fs_glow_extract, 1) || !link_program(&V.glow_blur, &k_fs_glow_blur, 1) ||
      !link_program(&V.glow_composite, &k_fs_glow_composite, 1) || !link_program(&V.glow_spot, &k_fs_glow_spot, 1)) {
    fprintf(stderr, "video: brilho indisponível\n");
    V.glow_extract.id = 0;
  }
  if (!link_program(&V.light, &k_fs_light, 1)) {
    fprintf(stderr, "video: luz no cenário indisponível\n");
    V.light.id = 0;
  }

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

static void target_free(Target *t) {
  if (t->fbo) glDeleteFramebuffers(1, &t->fbo);
  if (t->tex) glDeleteTextures(1, &t->tex);
  memset(t, 0, sizeof(*t));
}

static void detail_free(void) {
  if (V.detail_tex) glDeleteTextures(1, &V.detail_tex);
  if (V.detail_layers_tex) glDeleteTextures(1, &V.detail_layers_tex);
  if (V.detail_colors_tex) glDeleteTextures(1, &V.detail_colors_tex);
  V.detail_tex = V.detail_layers_tex = V.detail_colors_tex = 0;
}

void video_shutdown(void) {
  Program *glow[4] = {&V.glow_extract, &V.glow_blur, &V.glow_composite, &V.glow_spot};
  for (int i = 0; i < 4; i++)
    if (glow[i]->id) glDeleteProgram(glow[i]->id);
  if (V.light.id) glDeleteProgram(V.light.id);
  target_free(&V.light_t);
  target_free(&V.light_t2);
  target_free(&V.light_e);
  target_free(&V.light_h1);
  target_free(&V.light_h2);
  target_free(&V.light_q1);
  target_free(&V.light_q2);
  if (V.light_emit_tex) glDeleteTextures(1, &V.light_emit_tex);
  if (V.light_layers_tex) glDeleteTextures(1, &V.light_layers_tex);
  if (V.light_lut_tex) glDeleteTextures(1, &V.light_lut_tex);
  if (V.reveal_colors_tex) glDeleteTextures(1, &V.reveal_colors_tex);
  if (V.reveal_pal_tex) glDeleteTextures(1, &V.reveal_pal_tex);
  Target *tg[5] = {&V.glow_e, &V.glow_t, &V.glow_b1, &V.glow_h, &V.glow_b2};
  for (int i = 0; i < 5; i++) target_free(tg[i]);
  if (V.glow_mask_tex) glDeleteTextures(1, &V.glow_mask_tex);
  if (V.glow_color_tex) glDeleteTextures(1, &V.glow_color_tex);
  for (int i = 0; i < VIDEO_FILTER_COUNT; i++)
    if (V.game[i].id) glDeleteProgram(V.game[i].id);
  if (V.overlay.id) glDeleteProgram(V.overlay.id);
  if (V.game_tex) glDeleteTextures(1, &V.game_tex);
  detail_free();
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
  V.glow_valid = false; /* a máscara (se houver) vem em seguida */
  V.glow_color_valid = false;
  V.light_valid = false;
  V.detail = false;
  V.nspots = 0;
  if (V.pixels)
    for (int y = 0; y < h; y++) memcpy(V.pixels + (size_t)y * w, rgba + (size_t)y * pitch, (size_t)w * 4);
  glBindTexture(GL_TEXTURE_2D, V.game_tex);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
  glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, V.pixels ? V.pixels : rgba);
}

static void upload_bytes(GLuint tex, int w, int h, int pitch, const uint8_t *bytes) {
  glBindTexture(GL_TEXTURE_2D, tex);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glPixelStorei(GL_UNPACK_ROW_LENGTH, pitch);
  glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RED, GL_UNSIGNED_BYTE, bytes);
  glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
}

void video_upload_detail(const uint32_t *rgba, const uint8_t *layers, const uint8_t *colors) {
  if (!rgba || !V.game_tex || !V.img_w) return;
  const int w = 2 * V.img_w, h = 2 * V.img_h;
  if (w != V.detail_w || h != V.detail_h || !V.detail_tex) {
    detail_free();
    V.detail_tex = make_texture(w, h, GL_RGBA8, GL_RGBA, NULL, GL_NEAREST);
    V.detail_layers_tex = make_texture(w, h, GL_R8, GL_RED, NULL, GL_NEAREST);
    V.detail_colors_tex = make_texture(w, h, GL_R8, GL_RED, NULL, GL_NEAREST);
    V.detail_w = w;
    V.detail_h = h;
  }
  glBindTexture(GL_TEXTURE_2D, V.detail_tex);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
  glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
  if (layers) upload_bytes(V.detail_layers_tex, w, h, w, layers);
  if (colors) upload_bytes(V.detail_colors_tex, w, h, w, colors);
  V.detail = true;
  V.detail_layers = layers != NULL;
  V.detail_colors = colors != NULL;
}

void video_set_glow_strength(float strength) { V.glow_strength = strength > 0 ? strength : 0; }

void video_upload_glow(const uint8_t *mask, int w, int h, int pitch) {
  V.glow_valid = false;
  V.glow_color_valid = false;
  if (!mask || w <= 0 || h <= 0 || !V.glow_extract.id) return;
  if (w != V.glow_mask_w || h != V.glow_mask_h || !V.glow_mask_tex) {
    if (V.glow_mask_tex) glDeleteTextures(1, &V.glow_mask_tex);
    V.glow_mask_tex = make_texture(w, h, GL_R8, GL_RED, NULL, GL_NEAREST);
    V.glow_mask_w = w;
    V.glow_mask_h = h;
  }
  glBindTexture(GL_TEXTURE_2D, V.glow_mask_tex);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glPixelStorei(GL_UNPACK_ROW_LENGTH, pitch);
  glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RED, GL_UNSIGNED_BYTE, mask);
  glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
  V.glow_valid = true;
}

void video_upload_glow_color(const uint32_t *rgba, int w, int h, int pitch) {
  V.glow_color_valid = false;
  if (!rgba || w <= 0 || h <= 0 || !V.glow_extract.id) return;
  if (w != V.glow_color_w || h != V.glow_color_h || !V.glow_color_tex) {
    if (V.glow_color_tex) glDeleteTextures(1, &V.glow_color_tex);
    V.glow_color_tex = make_texture(w, h, GL_RGBA8, GL_RGBA, NULL, GL_NEAREST);
    V.glow_color_w = w;
    V.glow_color_h = h;
  }
  glBindTexture(GL_TEXTURE_2D, V.glow_color_tex);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
  glPixelStorei(GL_UNPACK_ROW_LENGTH, pitch);
  glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
  glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
  V.glow_color_valid = true;
}

void video_upload_reveal(const VideoReveal *r) {
  V.reveal_pending = r && r->colors && r->gain > 0;
  if (!V.reveal_pending) return;
  V.reveal_colors = r->colors;
  V.reveal_pitch = r->pitch;
  memcpy(V.reveal_palette, r->palette, sizeof(V.reveal_palette));
  V.reveal[0] = r->sub[0];
  V.reveal[1] = r->sub[1];
  V.reveal[2] = r->sub[2];
  V.reveal[3] = r->gain;
  V.reveal_mask = 0;
  for (int i = 0; i < 5; i++)
    if (r->layer[i]) V.reveal_mask |= 1 << i;
}

/* Manda para a GPU o pedido de video_upload_reveal, com o tamanho da imagem. */
static void upload_reveal(int w, int h) {
  V.reveal_on = false;
  if (!V.reveal_pending) return;
  V.reveal_pending = false;
  if (w != V.reveal_w || h != V.reveal_h || !V.reveal_colors_tex) {
    if (V.reveal_colors_tex) glDeleteTextures(1, &V.reveal_colors_tex);
    V.reveal_colors_tex = make_texture(w, h, GL_R8, GL_RED, NULL, GL_NEAREST);
    V.reveal_w = w;
    V.reveal_h = h;
  }
  if (!V.reveal_pal_tex) V.reveal_pal_tex = make_texture(256, 1, GL_RGBA8, GL_RGBA, NULL, GL_NEAREST);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glBindTexture(GL_TEXTURE_2D, V.reveal_colors_tex);
  glPixelStorei(GL_UNPACK_ROW_LENGTH, V.reveal_pitch);
  glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RED, GL_UNSIGNED_BYTE, V.reveal_colors);
  glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
  glBindTexture(GL_TEXTURE_2D, V.reveal_pal_tex);
  glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 1, GL_RGBA, GL_UNSIGNED_BYTE, V.reveal_palette);
  V.reveal_on = true;
}

void video_upload_light(const uint8_t *layers, int w, int h, int pitch, const float weight[256],
                        const VideoLight *lights, int n, const uint8_t *emit, float strength,
                        const VideoDepth *depth, const VideoShadow *shadow) {
  V.light_valid = false;
  V.light_emit_valid = false;
  if (n < 0) n = 0;
  if (shadow && shadow->n <= 0) shadow = NULL;
  V.reveal_on = false;
  if (!layers || !weight || w <= 0 || h <= 0 || !V.light.id || strength <= 0 ||
      (n == 0 && !emit && !depth && !shadow)) {
    V.reveal_pending = false;
    return;
  }
  upload_reveal(w, h);
  if (w != V.light_w || h != V.light_h || !V.light_layers_tex) {
    if (V.light_layers_tex) glDeleteTextures(1, &V.light_layers_tex);
    if (V.light_emit_tex) glDeleteTextures(1, &V.light_emit_tex);
    V.light_layers_tex = make_texture(w, h, GL_R8, GL_RED, NULL, GL_NEAREST);
    V.light_emit_tex = make_texture(w, h, GL_R8, GL_RED, NULL, GL_NEAREST);
    V.light_w = w;
    V.light_h = h;
  }
  if (emit && V.glow_extract.id) {
    glBindTexture(GL_TEXTURE_2D, V.light_emit_tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, pitch);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RED, GL_UNSIGNED_BYTE, emit);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    V.light_emit_valid = true;
  }
  glBindTexture(GL_TEXTURE_2D, V.light_layers_tex);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glPixelStorei(GL_UNPACK_ROW_LENGTH, pitch);
  glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RED, GL_UNSIGNED_BYTE, layers);
  glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
  /* R: peso da luz; G: peso do fundo distante (profundidade); B: projeta
   * sombra; A: recebe sombra. */
  uint8_t lut[256 * 4];
#define LUT_BYTE(v) (uint8_t)(((v) < 0 ? 0.0f : (v) > 1 ? 1.0f : (v)) * 255.0f + 0.5f)
  for (int i = 0; i < 256; i++) {
    lut[i * 4] = LUT_BYTE(weight[i]);
    lut[i * 4 + 1] = depth ? LUT_BYTE(depth->weight[i]) : 0;
    lut[i * 4 + 2] = shadow ? shadow->caster[i] : 0;
    lut[i * 4 + 3] = shadow ? LUT_BYTE(shadow->receiver[i]) : 0;
  }
#undef LUT_BYTE
  if (!V.light_lut_tex) V.light_lut_tex = make_texture(256, 1, GL_RGBA8, GL_RGBA, NULL, GL_NEAREST);
  glBindTexture(GL_TEXTURE_2D, V.light_lut_tex);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 1, GL_RGBA, GL_UNSIGNED_BYTE, lut);
  memset(V.light_sparam, 0, sizeof(V.light_sparam));
  int sn = 0;
  if (shadow) {
    sn = shadow->n > VIDEO_MAX_SHADOWS ? VIDEO_MAX_SHADOWS : shadow->n;
    for (int i = 0; i < sn; i++) {
      V.light_shadow[i * 4 + 0] = shadow->x[i];
      V.light_shadow[i * 4 + 1] = shadow->y[i];
      V.light_shadow[i * 4 + 2] = shadow->size[i];
      V.light_shadow[i * 4 + 3] = 0;
    }
    V.light_sparam[0] = shadow->depth;
    V.light_sparam[1] = shadow->floor_y;
    V.light_sparam[2] = (float)sn;
    V.light_sparam[3] = shadow->dark;
  }
  V.light_depth[0] = depth ? depth->haze[0] : 0;
  V.light_depth[1] = depth ? depth->haze[1] : 0;
  V.light_depth[2] = depth ? depth->haze[2] : 0;
  V.light_depth[3] = depth ? 1.0f : 0.0f;
  if (n > VIDEO_MAX_LIGHTS) n = VIDEO_MAX_LIGHTS;
  for (int i = 0; i < n; i++) {
    float r = lights[i].radius > 1 ? lights[i].radius : 1;
    V.light_pos[i * 4 + 0] = lights[i].x;
    V.light_pos[i * 4 + 1] = lights[i].y;
    V.light_pos[i * 4 + 2] = 1.0f / (r * r);
    V.light_pos[i * 4 + 3] = lights[i].power;
    V.light_col[i * 4 + 0] = lights[i].r;
    V.light_col[i * 4 + 1] = lights[i].g;
    V.light_col[i * 4 + 2] = lights[i].b;
    V.light_col[i * 4 + 3] = lights[i].shadow > 0 && lights[i].shadow <= sn ? (float)lights[i].shadow : 0.0f;
  }
  V.light_n = n;
  V.light_strength = strength;
  V.light_valid = true;
}

void video_glow_spot(float x, float y, float radius, uint32_t rgba) {
  if (V.nspots >= GLOW_MAX_SPOTS || radius <= 0) return;
  V.spots[V.nspots].x = x;
  V.spots[V.nspots].y = y;
  V.spots[V.nspots].r = radius;
  V.spots[V.nspots].rgba = rgba;
  V.nspots++;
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

static void draw_glow(void);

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

void video_image_update(int image, const uint32_t *rgba, int w, int h) {
  if (image < 0 || image >= V.nimages || w <= 0 || h <= 0) return;
  flush(); /* o que já foi pedido usa o conteúdo antigo */
  glBindTexture(GL_TEXTURE_2D, V.images[image]);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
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

static float s_pixel_aspect[2] = {1.0f, 8.0f / 7.0f}; /* pixel quadrado, TV */

void video_set_pixel_aspect(float square, float tv) {
  s_pixel_aspect[0] = square;
  s_pixel_aspect[1] = tv;
}

static void layout(void) {
  float iw = (float)V.img_w, ih = (float)V.img_h;
  float par = s_pixel_aspect[V.set.aspect == VIDEO_ASPECT_TV];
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

static bool target_ensure(Target *t, int w, int h);
static void begin_target(const Target *t, const Program *p);
static void draw_rect(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1);

static void blur(const Target *src, const Target *dst, float dx, float dy, float sigma);

/* Luz no cenário: desenha a imagem iluminada em light_t e devolve a textura
 * que os filtros devem ler (a original, sem luz). detail: é a que tem o dobro
 * da resolução (video_upload_detail). */
static GLuint draw_light(bool *detail) {
  const GLuint unlit = V.detail ? V.detail_tex : V.game_tex;
  *detail = V.detail;
  if (!V.light_valid || !V.light.id || V.light_w != V.img_w || V.light_h != V.img_h) return unlit;
  if (!V.detail_layers || (V.reveal_on && !V.detail_colors)) *detail = false;
  const int sub = *detail ? 2 : 1;
  Target *lit = *detail ? &V.light_t2 : &V.light_t;
  int w = V.img_w, h = V.img_h;
  GLint prev_fbo = 0;
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prev_fbo);
  bool emit = V.light_emit_valid;
  if (emit) {
    /* Luz de área: cor do jogo vezes a máscara, desfocada em meia e em um
     * quarto da resolução (uns 12 px do jogo de raio). */
    int w2 = (w + 1) / 2, h2 = (h + 1) / 2, w4 = (w + 3) / 4, h4 = (h + 3) / 4;
    emit = target_ensure(&V.light_e, w, h) && target_ensure(&V.light_h1, w2, h2) &&
           target_ensure(&V.light_h2, w2, h2) && target_ensure(&V.light_q1, w4, h4) &&
           target_ensure(&V.light_q2, w4, h4);
    if (emit) {
      glDisable(GL_BLEND);
      const Program *e = &V.glow_extract;
      begin_target(&V.light_e, e);
      glUniform1i(e->tex, 0);
      glUniform1i(e->tex2, 1);
      glUniform1i(e->mask, 2);
      glUniform4f(e->gain, 0.0f, 0.0f, 0.0f, 0.0f);
      glActiveTexture(GL_TEXTURE0 + 2);
      glBindTexture(GL_TEXTURE_2D, V.light_emit_tex);
      glActiveTexture(GL_TEXTURE1);
      glBindTexture(GL_TEXTURE_2D, V.light_emit_tex);
      glActiveTexture(GL_TEXTURE0);
      glBindTexture(GL_TEXTURE_2D, V.game_tex);
      draw_rect(0, 0, (float)w, (float)h, 0, 0, 1, 1);
      blur(&V.light_e, &V.light_h1, 1, 0, 2.0f);
      blur(&V.light_h1, &V.light_h2, 0, 1, 2.0f);
      blur(&V.light_h2, &V.light_q1, 1, 0, 3.0f);
      blur(&V.light_q1, &V.light_q2, 0, 1, 3.0f);
    }
  }
  if (!target_ensure(lit, w * sub, h * sub)) {
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prev_fbo);
    glViewport(0, 0, V.fb_w, V.fb_h);
    V.light.id = 0;
    fprintf(stderr, "video: framebuffer da luz incompleto; luz desligada\n");
    *detail = V.detail;
    return unlit;
  }
  glDisable(GL_BLEND);
  const Program *p = &V.light;
  begin_target(lit, p);
  glUniform1f(p->sub, (float)sub);
  glUniform1i(p->tex, 0);
  glUniform1i(p->tex2, 1);
  glUniform1i(p->mask, 2);
  glUniform4fv(p->lpos, V.light_n, V.light_pos);
  glUniform4fv(p->lcol, V.light_n, V.light_col);
  glUniform4f(p->gain, V.light_strength, (float)V.light_n, 0.9f, 0.07f);
  glUniform1i(p->emit, 3);
  glUniform2f(p->size, (float)w, (float)h);
  glUniform1f(p->sigma, emit ? 2.2f : 0.0f);
  glUniform4fv(p->depth, 1, V.light_depth);
  glUniform4fv(p->sparam, 1, V.light_sparam);
  if (V.light_sparam[2] > 0) glUniform4fv(p->shadow, (int)V.light_sparam[2], V.light_shadow);
  glUniform1i(p->colors, 4);
  glUniform1i(p->pal, 5);
  glUniform4f(p->reveal, V.reveal[0], V.reveal[1], V.reveal[2], V.reveal_on ? V.reveal[3] : 0.0f);
  glUniform1i(p->rmask, V.reveal_mask);
  glActiveTexture(GL_TEXTURE0 + 5);
  glBindTexture(GL_TEXTURE_2D, V.reveal_on ? V.reveal_pal_tex : V.white_tex);
  glActiveTexture(GL_TEXTURE0 + 4);
  glBindTexture(GL_TEXTURE_2D, !V.reveal_on ? V.white_tex : *detail ? V.detail_colors_tex : V.reveal_colors_tex);
  glActiveTexture(GL_TEXTURE0 + 3);
  glBindTexture(GL_TEXTURE_2D, emit ? V.light_q2.tex : V.white_tex);
  glActiveTexture(GL_TEXTURE0 + 2);
  glBindTexture(GL_TEXTURE_2D, V.light_lut_tex);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, *detail ? V.detail_layers_tex : V.light_layers_tex);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, *detail ? V.detail_tex : V.game_tex);
  draw_rect(0, 0, (float)(w * sub), (float)(h * sub), 0, 0, 1, 1);
  glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prev_fbo);
  glViewport(0, 0, V.fb_w, V.fb_h);
  return lit->tex;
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

  bool detail;
  GLuint src_tex = draw_light(&detail);
  const float sub = detail ? 2.0f : 1.0f;
  const Program *p = &V.game[V.set.filter];
  glUseProgram(p->id);
  set_xform(p);
  glUniform1i(p->tex, 0);
  glUniform2f(p->src, (float)V.img_w, (float)V.img_h);
  glUniform2f(p->texels, (float)V.img_w * sub, (float)V.img_h * sub);
  glUniform1f(p->sub, sub);
  glUniform2f(p->out, V.gw, V.gh);
  if (p->curve >= 0) glUniform1f(p->curve, V.set.curvature ? 1.0f : 0.0f);
  if (p->grade >= 0) {
    const float *g = k_grade[V.set.color < VIDEO_COLOR_COUNT ? V.set.color : 0];
    glUniform4f(p->grade, g[0], g[1], g[2], 0.0f);
  }
  /* A máscara de abertura só faz sentido com uns 3 pixels da janela por
   * pixel do jogo; abaixo disso vira moiré. */
  if (p->mask >= 0) glUniform1f(p->mask, V.gsx >= 3.0f ? 1.0f : 0.0f);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, src_tex);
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
  draw_glow();
}

/* ---- brilho ------------------------------------------------------------- */

static bool target_ensure(Target *t, int w, int h) {
  if (t->tex && t->w == w && t->h == h) return true;
  target_free(t);
  t->tex = make_texture(w, h, GL_RGBA8, GL_RGBA, NULL, GL_LINEAR);
  glGenFramebuffers(1, &t->fbo);
  glBindFramebuffer(GL_FRAMEBUFFER, t->fbo);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->tex, 0);
  bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
  t->w = w;
  t->h = h;
  return ok;
}

/* Retângulo de (x0, y0) a (x1, y1) com UV de (u0, v0) a (u1, v1), no
 * programa em uso (com o u_xform já posto). */
static void draw_rect(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1) {
  Vertex q[6] = {
      {x0, y0, u0, v0, 0xFFFFFFFF}, {x1, y0, u1, v0, 0xFFFFFFFF}, {x0, y1, u0, v1, 0xFFFFFFFF},
      {x1, y0, u1, v0, 0xFFFFFFFF}, {x1, y1, u1, v1, 0xFFFFFFFF}, {x0, y1, u0, v1, 0xFFFFFFFF},
  };
  glBindVertexArray(V.vao);
  glBindBuffer(GL_ARRAY_BUFFER, V.vbo);
  glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(q), q);
  glDrawArrays(GL_TRIANGLES, 0, 6);
}

/* Passada para dentro de uma textura, em pixels dela, sem inverter y (a
 * linha 0 da imagem fica na linha 0 da textura). */
static void begin_target(const Target *t, const Program *p) {
  glBindFramebuffer(GL_FRAMEBUFFER, t->fbo);
  glViewport(0, 0, t->w, t->h);
  glUseProgram(p->id);
  glUniform4f(p->xform, 2.0f / (float)t->w, 2.0f / (float)t->h, -1.0f, -1.0f);
}

static void blur(const Target *src, const Target *dst, float dx, float dy, float sigma) {
  const Program *p = &V.glow_blur;
  begin_target(dst, p);
  glUniform1i(p->tex, 0);
  glUniform2f(p->size, (float)dst->w, (float)dst->h);
  glUniform2f(p->dir, dx, dy);
  glUniform1f(p->sigma, sigma);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, src->tex);
  draw_rect(0, 0, (float)dst->w, (float)dst->h, 0, 0, 1, 1);
}

/* Posição na tela de um ponto da imagem do jogo (u, v de 0 a 1), desfazendo
 * a curvatura do CRT (o shader lê a imagem em curve(uv)). */
static void glow_screen_pos(float u, float v, bool curved, float *sx, float *sy) {
  float x = u, y = v;
  if (curved) {
    /* curve(s) = t: algumas iterações de ponto fixo bastam (a curva é suave). */
    float tx = u * 2 - 1, ty = v * 2 - 1, cx = tx, cy = ty;
    for (int i = 0; i < 4; i++) {
      cx = tx / (1.0f + 0.035f * cy * cy);
      cy = ty / (1.0f + 0.05f * cx * cx);
    }
    x = cx * 0.5f + 0.5f;
    y = cy * 0.5f + 0.5f;
  }
  *sx = V.gx + x * V.gw;
  *sy = V.gy + y * V.gh;
}

/* Brilho por cima do jogo já desenhado: os pixels marcados com a própria
 * cor, desfocados em duas escalas, e os rastros. */
static void draw_glow(void) {
  if (V.glow_strength <= 0 || !V.glow_valid || !V.glow_extract.id) return;
  int w = V.img_w, h = V.img_h;
  if (w != V.glow_mask_w || h != V.glow_mask_h) return;
  int w2 = (w + 1) / 2, h2 = (h + 1) / 2;
  GLint prev_fbo = 0;
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prev_fbo);
  bool ok = target_ensure(&V.glow_e, w, h) && target_ensure(&V.glow_t, w, h) && target_ensure(&V.glow_b1, w, h) &&
            target_ensure(&V.glow_h, w2, h2) && target_ensure(&V.glow_b2, w2, h2);
  if (!ok) {
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prev_fbo);
    glViewport(0, 0, V.fb_w, V.fb_h);
    V.glow_extract.id = 0; /* não tenta de novo a cada quadro */
    fprintf(stderr, "video: framebuffer do brilho incompleto; brilho desligado\n");
    return;
  }
  glDisable(GL_BLEND);
  /* 1. pixels marcados, com a própria cor */
  const Program *p = &V.glow_extract;
  begin_target(&V.glow_e, p);
  glUniform1i(p->tex, 0);
  glUniform1i(p->tex2, 1);
  glUniform1i(p->mask, 2);
  bool color = V.glow_color_valid && V.glow_color_w == w && V.glow_color_h == h;
  glUniform4f(p->gain, color ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f);
  glActiveTexture(GL_TEXTURE0 + 2);
  glBindTexture(GL_TEXTURE_2D, color ? V.glow_color_tex : V.glow_mask_tex);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, V.glow_mask_tex);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, V.game_tex);
  draw_rect(0, 0, (float)w, (float)h, 0, 0, 1, 1);
  /* 2. halo curto (3 px do jogo) e largo (9 px, em meia resolução) */
  blur(&V.glow_e, &V.glow_t, 1, 0, 3.0f);
  blur(&V.glow_t, &V.glow_b1, 0, 1, 3.0f);
  blur(&V.glow_b1, &V.glow_h, 1, 0, 4.5f);
  blur(&V.glow_h, &V.glow_b2, 0, 1, 4.5f);

  /* 3. por cima do jogo */
  glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prev_fbo);
  glViewport(0, 0, V.fb_w, V.fb_h);
  glEnable(GL_BLEND);
  glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_COLOR);
  bool curved = V.set.filter == VIDEO_FILTER_CRT && V.set.curvature;
  p = &V.glow_composite;
  glUseProgram(p->id);
  set_xform(p);
  glUniform1i(p->tex, 0);
  glUniform1i(p->tex2, 1);
  glUniform1i(p->mask, 2);
  glUniform1f(p->curve, curved ? 1.0f : 0.0f);
  glUniform4f(p->gain, 1.1f, 1.0f, V.glow_strength, 0.35f);
  glActiveTexture(GL_TEXTURE0 + 2);
  glBindTexture(GL_TEXTURE_2D, V.glow_mask_tex);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, V.glow_b2.tex);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, V.glow_b1.tex);
  draw_rect(V.gx, V.gy, V.gx + V.gw, V.gy + V.gh, 0, 0, 1, 1);

  /* 4. rastros: quads no lote (vazio aqui, no começo do quadro), desenhados
   * já com o programa das manchas */
  if (V.nspots) {
    p = &V.glow_spot;
    glUseProgram(p->id);
    set_xform(p);
    float sx = V.gw / (float)w, sy = V.gh / (float)h;
    float k = V.glow_strength;
    V.nverts = 0;
    for (int i = 0; i < V.nspots && V.nverts + 6 <= MAX_VERTS; i++) {
      float cx, cy;
      glow_screen_pos(V.spots[i].x / (float)w, V.spots[i].y / (float)h, curved, &cx, &cy);
      float rx = V.spots[i].r * sx * 3.0f, ry = V.spots[i].r * sy * 3.0f;
      uint32_t c = V.spots[i].rgba;
      float a = (float)(c & 0xFF) * k;
      uint32_t ca = to_bytes((c & 0xFFFFFF00u) | (uint32_t)(a > 255.0f ? 255 : (int)a));
      Vertex q[6] = {
          {cx - rx, cy - ry, -3, -3, ca}, {cx + rx, cy - ry, 3, -3, ca}, {cx - rx, cy + ry, -3, 3, ca},
          {cx + rx, cy - ry, 3, -3, ca},  {cx + rx, cy + ry, 3, 3, ca},  {cx - rx, cy + ry, -3, 3, ca},
      };
      memcpy(V.verts + V.nverts, q, sizeof(q));
      V.nverts += 6;
    }
    glBindVertexArray(V.vao);
    glBindBuffer(GL_ARRAY_BUFFER, V.vbo);
    glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)(V.nverts * sizeof(Vertex)), V.verts);
    glDrawArrays(GL_TRIANGLES, 0, V.nverts);
    V.nverts = 0;
  }
  glDisable(GL_BLEND);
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

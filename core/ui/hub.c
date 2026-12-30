/* Tela inicial do hub: ver hub.h. */
#include "hub.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "host/host.h"
#include "input/input.h"
#include "input/touch.h"
#include "launcher/rom_verify.h"
#include "options/profile.h"
#include "ui/menu.h"
#include "ui/i18n.h"
#include "ui/theme.h"
#include "video/video.h"

void hub_init(Hub *h, const HubGame *games, int count) {
  memset(h, 0, sizeof(*h));
  h->games = games;
  h->count = count;
}

/* Posições da tela inicial, em pixels, comuns ao desenho e ao toque. A tela é
 * pensada em 480 x 270 unidades (core/ui/theme). */
#define HUB_COLS 3

typedef struct HubLayout {
  float u, ox, oy;
  float grid_x, grid_y, tile_w, tile_h, gap_x, gap_y;
  float lcd_x, lcd_y, lcd_w, lcd_h;
  float foot_y, foot_h;
  float mode_x, mode_y, mode_w, mode_h; /* chave Original | Remaster */
} HubLayout;

static void layout(int count, int fb_w, int fb_h, HubLayout *L) {
  float u = theme_unit(fb_w, fb_h, &L->ox, &L->oy);
  L->u = u;
  int rows = (count + HUB_COLS - 1) / HUB_COLS;
  if (rows < 1) rows = 1;
  L->grid_x = L->ox + 18 * u;
  L->grid_y = L->oy + 66 * u;
  L->gap_x = 9 * u;
  L->gap_y = 11 * u;
  float grid_w = 298 * u, grid_h = 164 * u;
  L->tile_w = floorf((grid_w - L->gap_x * (HUB_COLS - 1)) / HUB_COLS);
  L->tile_h = floorf((grid_h - L->gap_y * (float)(rows - 1)) / (float)rows);
  L->lcd_x = L->ox + 328 * u;
  L->lcd_y = L->grid_y;
  L->lcd_w = 134 * u;
  L->lcd_h = grid_h;
  L->mode_x = L->lcd_x;
  L->mode_y = L->oy + 13 * u;
  L->mode_w = L->lcd_w;
  L->mode_h = 18 * u;
  L->foot_y = L->oy + 242 * u;
  L->foot_h = 20 * u;
}

static void tile_rect(const HubLayout *L, int i, float *x, float *y) {
  *x = L->grid_x + (float)(i % HUB_COLS) * (L->tile_w + L->gap_x);
  *y = L->grid_y + (float)(i / HUB_COLS) * (L->tile_h + L->gap_y);
}

/* Engrenagem das opções no canto de cima, à direita, de cada jogo disponível. */
static void cog_rect(const HubLayout *L, int i, float *x, float *y, float *size) {
  float tx, ty;
  tile_rect(L, i, &tx, &ty);
  *size = roundf(15 * L->u);
  *x = tx + L->tile_w - *size - 4 * L->u;
  *y = ty + 4 * L->u;
}

static void select_game(Hub *h, int i) {
  if (i == h->selected) return;
  h->selected = i;
  h->status[0] = 0;
}

static void set_status(Hub *h, bool error, const char *msg) {
  snprintf(h->status, sizeof(h->status), "%s", tr(msg));
  h->status_error = error;
}

/* Os seletores de arquivo (Android) só entregam um arquivo: o .bin. */
static const char k_pick_disc[] = "Escolha o arquivo .bin do disco.";
static const char k_drop_disc[] = "Arraste o .cue ou o .bin do disco para a janela.";
static bool on_disc(const HubGame *g) { return strcmp(g->platform, "PS1") == 0; }

static bool verify(Hub *h, const HubGame *g, const char *path, bool quiet) {
  RomSpec spec;
  char err[256];
  if (!rom_spec_parse(g->rom_toml, g->id, &spec, err, sizeof(err))) {
    if (!quiet) set_status(h, true, "Configuração do jogo não encontrada.");
    return false;
  }
  RomVerifyResult r;
  /* quiet: um arquivo que já tinha sido conferido inteiro ao ser escolhido. */
  RomVerifyStatus st = quiet ? rom_verify_quick(path, &spec, &r) : rom_verify_file(path, &spec, &r);
  if (st == ROM_VERIFY_OK) return true;
  if (!quiet) {
    char msg[256];
    if (st == ROM_VERIFY_IO_ERROR) snprintf(msg, sizeof(msg), "%s", tr("Não foi possível ler o arquivo."));
    else snprintf(msg, sizeof(msg), tr("Essa não é a ROM esperada: %s."), spec.title);
    set_status(h, true, msg);
  }
  return false;
}

bool hub_check_saved_rom(Hub *h, int game, const Options *o) {
  const HubGame *g = &h->games[game];
  if (!g->rom_toml) return false;
  char key[64];
  snprintf(key, sizeof(key), "rom.%s", g->id);
  const char *path = options_get(o, key, NULL);
  if (!path || !*path || !verify(h, g, path, true)) return false;
  snprintf(h->rom_path, sizeof(h->rom_path), "%s", path);
  return true;
}

HubEvent hub_handle(Hub *h, InputAction a, const Options *o) {
  switch (a) {
  case INPUT_ACTION_LEFT:
    select_game(h, (h->selected + h->count - 1) % h->count);
    break;
  case INPUT_ACTION_RIGHT:
    select_game(h, (h->selected + 1) % h->count);
    break;
  case INPUT_ACTION_UP:
  case INPUT_ACTION_DOWN: {
    /* Mesma coluna, linha de cima ou de baixo (dá a volta). */
    int rows = (h->count + HUB_COLS - 1) / HUB_COLS;
    int col = h->selected % HUB_COLS, row = h->selected / HUB_COLS;
    for (int k = 0; k < rows; k++) {
      row = (row + (a == INPUT_ACTION_UP ? rows - 1 : 1)) % rows;
      if (row * HUB_COLS + col < h->count) break;
    }
    select_game(h, row * HUB_COLS + col);
    break;
  }
  case INPUT_ACTION_ACCEPT: {
    const HubGame *g = &h->games[h->selected];
    if (!g->rom_toml) {
      set_status(h, false, "Esse jogo ainda não está disponível.");
      break;
    }
    if (hub_check_saved_rom(h, h->selected, o)) return HUB_EVENT_LAUNCH;
    if (host_request_file()) set_status(h, false, on_disc(g) ? k_pick_disc : "Escolha o arquivo da ROM.");
    else set_status(h, false, on_disc(g) ? k_drop_disc : "Arraste o arquivo da ROM para esta janela.");
    break;
  }
  case INPUT_ACTION_OPTIONS:
    if (!h->games[h->selected].rom_toml) {
      set_status(h, false, "Esse jogo ainda não está disponível.");
      break;
    }
    return HUB_EVENT_OPTIONS;
  case INPUT_ACTION_PROFILE:
    h->want_profile = -1;
    return HUB_EVENT_PROFILE;
  case INPUT_ACTION_POINTER: {
    /* Toque num jogo: o primeiro escolhe, o segundo (no já escolhido) joga.
     * Tocar no visor é o mesmo que tocar de novo no escolhido. A engrenagem
     * abre as opções direto. */
    float px, py;
    touch_pointer(&px, &py);
    int fw, fh;
    host_drawable_size(&fw, &fh);
    HubLayout L;
    layout(h->count, fw, fh, &L);
    for (int i = 0; i < h->count; i++) {
      if (!h->games[i].rom_toml) continue;
      float cx, cy, cs, m = 5 * L.u; /* área de toque maior que o desenho */
      cog_rect(&L, i, &cx, &cy, &cs);
      if (px < cx - m || px >= cx + cs + m || py < cy - m || py >= cy + cs + m) continue;
      select_game(h, i);
      return HUB_EVENT_OPTIONS;
    }
    float slack = 5 * L.u;
    if (px >= L.mode_x - slack && px < L.mode_x + L.mode_w + slack && py >= L.mode_y - slack &&
        py < L.mode_y + L.mode_h + slack * 2) {
      h->want_profile = px < L.mode_x + L.mode_w * 0.5f ? PROFILE_ORIGINAL : PROFILE_REMASTER;
      return HUB_EVENT_PROFILE;
    }
    if (px >= L.lcd_x && px < L.lcd_x + L.lcd_w && py >= L.lcd_y && py < L.lcd_y + L.lcd_h)
      return hub_handle(h, INPUT_ACTION_ACCEPT, o);
    for (int i = 0; i < h->count; i++) {
      float x, y;
      tile_rect(&L, i, &x, &y);
      if (px < x || px >= x + L.tile_w || py < y || py >= y + L.tile_h) continue;
      if (i != h->selected) {
        select_game(h, i);
        break;
      }
      return hub_handle(h, INPUT_ACTION_ACCEPT, o);
    }
    break;
  }
  case INPUT_ACTION_MENU:
  case INPUT_ACTION_BACK:
    return HUB_EVENT_QUIT;
  default:
    break;
  }
  return HUB_EVENT_NONE;
}

HubEvent hub_drop_file(Hub *h, const char *path) {
  /* O jogo escolhido tem a vez; se o arquivo é de outro, vai para ele. */
  if (!h->games[h->selected].rom_toml || !verify(h, &h->games[h->selected], path, true))
    for (int i = 0; i < h->count; i++)
      if (i != h->selected && h->games[i].rom_toml && verify(h, &h->games[i], path, true)) {
        select_game(h, i);
        break;
      }
  const HubGame *g = &h->games[h->selected];
  if (!g->rom_toml) {
    set_status(h, true, "Escolha um jogo disponível antes de arrastar a ROM.");
    return HUB_EVENT_NONE;
  }
  if (!verify(h, g, path, false)) return HUB_EVENT_NONE;
  snprintf(h->rom_path, sizeof(h->rom_path), "%s", path);
  set_status(h, false, touch_used()          ? "ROM conferida. Toque no jogo para jogar."
                       : hub_input_pad_used() ? "ROM conferida. A para jogar."
                                              : "ROM conferida. Enter para jogar.");
  return HUB_EVENT_ROM_SET;
}

static const char *hint_text(void) {
  if (touch_used()) return tr("TOQUE: escolher   DE NOVO: jogar   ENGRENAGEM: opções   VOLTAR: sair");
  if (hub_input_pad_used()) return tr("DIRECIONAL: escolher   A: jogar   X: modo   Y: opções   B: sair");
  return tr("SETAS: escolher   ENTER: jogar   M: modo   TAB: opções   ESC: sair");
}

typedef enum { GAME_SOON, GAME_NO_ROM, GAME_READY } GameState;

static GameState game_state(const HubGame *g, const Options *o) {
  if (!g->rom_toml) return GAME_SOON;
  char key[64];
  snprintf(key, sizeof(key), "rom.%s", g->id);
  return options_get(o, key, NULL) ? GAME_READY : GAME_NO_ROM;
}

/* "X1" de "mmx1"; o id inteiro se não tiver esse formato. */
static void badge_text(const HubGame *g, char *out, size_t n) {
  size_t len = strlen(g->id);
  if (len >= 4 && strncmp(g->id, "mmx", 3) == 0) snprintf(out, n, "X%s", g->id + 3);
  else snprintf(out, n, "%s", g->id);
}

static void draw_centered(float cx, float y, float ts, const TextStyle *st, const char *text) {
  float w = video_text_width_styled(ts, st, text);
  video_draw_text_styled(floorf(cx - w * 0.5f), y, ts, st, text);
}

/* Engrenagem em pixel art (desenho próprio), gerada uma vez: 8 dentes, furo
 * no meio, luz vindo do alto à esquerda e contorno escuro. */
#define COG_PX 15
static int cog_image(void) {
  static int image = -2;
  if (image != -2) return image;
  uint32_t px[COG_PX * COG_PX];
  bool in[COG_PX * COG_PX];
  const float c = (COG_PX - 1) * 0.5f;
  for (int y = 0; y < COG_PX; y++)
    for (int x = 0; x < COG_PX; x++) {
      float dx = (float)x - c, dy = (float)y - c, r = sqrtf(dx * dx + dy * dy);
      /* Dente: até 1,5 px (medido no arco) do eixo mais perto, de 45 em 45 graus. */
      float a = atan2f(dy, dx), step = 0.78539816f;
      float d = fabsf(a - roundf(a / step) * step) * r;
      in[y * COG_PX + x] = r >= 2.0f && (r <= 5.0f || (d <= 1.5f && r <= 7.2f));
    }
  for (int y = 0; y < COG_PX; y++)
    for (int x = 0; x < COG_PX; x++) {
      uint32_t v = 0;
      if (in[y * COG_PX + x]) {
        float dx = (float)x - c, dy = (float)y - c;
        float light = -(dx + dy) / (COG_PX * 0.9f); /* -0.8 a 0.8 */
        /* Bytes R,G,B,A na memória. */
        v = light > 0.25f ? 0xFFFFF4E8u : light > -0.15f ? 0xFFD8C0A8u : light > -0.5f ? 0xFFA08470u : 0xFF6A5448u;
      } else {
        bool edge = false;
        for (int k = 0; k < 4 && !edge; k++) {
          int nx = x + (k == 0) - (k == 1), ny = y + (k == 2) - (k == 3);
          if (nx >= 0 && ny >= 0 && nx < COG_PX && ny < COG_PX && in[ny * COG_PX + nx]) edge = true;
        }
        if (edge) v = 0xFF281810u;
      }
      px[y * COG_PX + x] = v;
    }
  image = video_image_create(px, COG_PX, COG_PX);
  return image;
}

static void draw_cog(const HubLayout *L, int i, bool sel) {
  float x, y, s;
  cog_rect(L, i, &x, &y, &s);
  uint32_t tint = sel ? 0xFFFFFFFFu : 0x8C96AAFFu;
  video_draw_image(cog_image(), x, y, s, s, tint);
}

static void draw_tile(const HubLayout *L, const HubGame *g, GameState st, bool sel, float x, float y) {
  float u = L->u, w = L->tile_w, hh = L->tile_h;
  bool soon = st == GAME_SOON;
  theme_panel(x, y, w, hh, u, sel, soon);
  float cx = x + w * 0.5f;
  float big = theme_text_scale(u, 3), ts = theme_text_scale(u, 1);
  char badge[16];
  badge_text(g, badge, sizeof(badge));
  draw_centered(cx, y + 10 * u, big, soon ? &theme_chrome_off : &theme_chrome, badge);
  draw_centered(cx, y + 38 * u, ts, soon ? &theme_dim : &theme_white, g->title);
  char sub[64];
  snprintf(sub, sizeof(sub), "%s  %d", g->platform, g->year);
  draw_centered(cx, y + 49 * u, ts, &theme_dim, sub);
  /* Etiqueta com a luz de estado. */
  const char *tag = tr(st == GAME_READY ? "JOGAR" : st == GAME_NO_ROM ? "SEM ROM" : "EM BREVE");
  const TextStyle *ts_tag = st == GAME_READY ? &theme_ok : st == GAME_NO_ROM ? &theme_warn : &theme_dim;
  uint32_t led = st == GAME_READY ? 0x58F070FFu : st == GAME_NO_ROM ? 0xFFA020FFu : 0x3A4256FFu;
  if (sel && st == GAME_READY && (theme_ticks() / 400) % 2) led = 0xD8FFD8FFu;
  float tw = video_text_width_styled(ts, ts_tag, tag), lw = 5 * u, total = lw + 4 * u + tw;
  float tx = floorf(cx - total * 0.5f), ty = y + hh - 15 * u;
  video_fill_rect(tx - u * 0.5f, ty - u * 0.5f, lw + u, lw + u, 0x000000C0u);
  video_fill_rect(tx, ty, lw, lw, led);
  video_fill_rect(tx, ty, lw * 0.5f, lw * 0.5f, 0xFFFFFF60u);
  video_draw_text_styled(tx + lw + 4 * u, ty - 1 * u, ts, ts_tag, tag);
}

static const TextStyle k_lcd_alert = {{0xFFB0A0FFu, 0xFFB0A0FFu, 0xFF7060FFu, 0xFF7060FFu}, 0, 0x3A0E08FFu, false, true};

static void draw_lcd(const Hub *h, const HubLayout *L, GameState st) {
  const HubGame *g = &h->games[h->selected];
  float u = L->u, ts = theme_text_scale(u, 1);
  theme_lcd(L->lcd_x, L->lcd_y, L->lcd_w, L->lcd_h, u);
  float x = L->lcd_x + 10 * u, y = L->lcd_y + 12 * u, w = L->lcd_w - 20 * u;
  float lh = video_font_height(ts) + 2 * u;
  char line[96];
  snprintf(line, sizeof(line), tr("JOGO %d/%d"), h->selected + 1, h->count);
  video_draw_text_styled(x, y, ts, &theme_lcd_dim, line);
  y += lh * 1.3f;
  y += theme_text_wrap(x, y, ts, &theme_lcd_text, g->title, w, 2) + 2 * u;
  snprintf(line, sizeof(line), "%s  %d", g->platform, g->year);
  video_draw_text_styled(x, y, ts, &theme_lcd_text, line);
  y += lh * 1.2f;
  /* Pontilhado. */
  for (float dx = 0; dx < w; dx += 4 * u) video_fill_rect(x + dx, y, 2 * u, u, 0x3C9A48FFu);
  y += 7 * u;
  const char *state = tr(st == GAME_READY ? "ROM: OK" : st == GAME_NO_ROM ? "ROM: FALTANDO" : "EM BREVE");
  video_draw_text_styled(x, y, ts, st == GAME_NO_ROM ? &k_lcd_alert : &theme_lcd_text, state);
  y += lh * 1.4f;
  const char *msg = h->status;
  bool alert = h->status[0] && h->status_error;
  if (!msg[0]) {
    if (st == GAME_SOON) msg = "Esse jogo ainda não tem módulo no hub.";
    else if (st == GAME_READY) msg = touch_used() ? "Toque de novo para jogar." : "Pronto para jogar.";
    else if (touch_used() || hub_input_pad_used()) msg = "Confirme para escolher o arquivo da ROM.";
    else msg = on_disc(&h->games[h->selected]) ? k_drop_disc : "Arraste o arquivo da ROM para a janela.";
    msg = tr(msg);
  }
  int max_lines = (int)((L->lcd_y + L->lcd_h - 10 * u - y) / video_font_height(ts));
  float used = theme_text_wrap(x, y, ts, alert ? &k_lcd_alert : &theme_lcd_text, msg, w, max_lines);
  /* Cursor piscando no fim, como num terminal. */
  if ((theme_ticks() / 500) % 2 && y + used + video_font_height(ts) < L->lcd_y + L->lcd_h - 8 * u)
    video_fill_rect(x, y + used + 1 * u, 5 * u, 7 * u, 0x70F070FFu);
}

/* Chave Original | Remaster: a metade acesa é o modo de agora; com escolhas
 * feitas à mão, nenhuma acende. */
static void draw_mode(const HubLayout *L, const Options *o) {
  float u = L->u, ts = theme_text_scale(u, 1), half = floorf(L->mode_w * 0.5f);
  int now = options_get_choice(o, PROFILE_KEY, profile_values, PROFILE_ORIGINAL);
  video_fill_rect(L->mode_x - u, L->mode_y - u, L->mode_w + 2 * u, L->mode_h + 2 * u, 0x000000C0u);
  for (int i = 0; i < 2; i++) {
    bool on = i == now;
    float x = L->mode_x + (float)i * half, w = half;
    if (on) video_fill_rect_v(x, L->mode_y, w, L->mode_h, i ? 0xF0A830FFu : 0x4FB0F0FFu, i ? 0xA04008FFu : 0x1850A8FFu);
    else video_fill_rect_v(x, L->mode_y, w, L->mode_h, 0x2A3450FFu, 0x161C30FFu);
    video_fill_rect(x, L->mode_y, w, u, on ? 0xFFFFFF90u : 0xFFFFFF20u);
    draw_centered(x + w * 0.5f, L->mode_y + (L->mode_h - 7 * ts) * 0.5f, ts, on ? &theme_white : &theme_dim,
                  tr(profile_labels[i]));
  }
  static const char *const k_note[] = {"COMO NO CONSOLE", "MELHORIAS LIGADAS", "PERSONALIZADO"};
  draw_centered(L->mode_x + L->mode_w * 0.5f, L->mode_y + L->mode_h + 5 * u, ts, now == PROFILE_CUSTOM ? &theme_gold : &theme_dim,
                tr(k_note[now]));
}

void hub_draw(const Hub *h, const Options *o, int fb_w, int fb_h) {
  HubLayout L;
  layout(h->count, fb_w, fb_h, &L);
  float u = L.u, fw = (float)fb_w, fh = (float)fb_h;
  theme_background(fw, fh, u);

  /* Cabeçalho: nome em letras cromadas e a linha de metal. */
  float big = theme_text_scale(u, 2.75f), ts = theme_text_scale(u, 1);
  float tx = L.ox + 18 * u, ty = L.oy + 12 * u;
  tx += video_draw_text_styled(tx, ty, big, &theme_chrome, "MAVERICK");
  tx += video_text_width_styled(big, &theme_chrome, " ") * 1.5f;
  video_draw_text_styled(tx, ty, big, &theme_red, "HUB");
  video_draw_text_styled(L.ox + 19 * u, L.oy + 44 * u, ts, &theme_dim, tr("Recompilações estáticas da série X"));
  draw_mode(&L, o);
  theme_bar(0, L.oy + 54 * u, fw, 5 * u, u);

  for (int i = 0; i < h->count; i++) {
    float x, y;
    tile_rect(&L, i, &x, &y);
    draw_tile(&L, &h->games[i], game_state(&h->games[i], o), i == h->selected, x, y);
    if (h->games[i].rom_toml) draw_cog(&L, i, i == h->selected);
  }
  {
    float x, y;
    tile_rect(&L, h->selected, &x, &y);
    theme_brackets(x, y, L.tile_w, L.tile_h, u);
  }
  draw_lcd(h, &L, game_state(&h->games[h->selected], o));

  /* Rodapé com as dicas. */
  theme_bar(0, L.foot_y, fw, L.foot_h, u);
  const char *hint = hint_text();
  float hw = theme_hint_width(ts, hint);
  theme_hint(floorf((fw - hw) * 0.5f), L.foot_y + (L.foot_h - 7 * ts) * 0.5f, ts, hint);
}

void hub_draw_wait(int fb_w, int fb_h) {
  float ox, oy, u = theme_unit(fb_w, fb_h, &ox, &oy), ts = theme_text_scale(u, 1);
  const char *title = tr("Carregando o disco"), *text = tr("Aguarde um instante...");
  float w = 200 * u, need = video_text_width_styled(ts, &theme_white, text) + 24 * u, h = 48 * u;
  if (need > w) w = need;
  float x = floorf(((float)fb_w - w) * 0.5f), y = floorf(((float)fb_h - h) * 0.5f);
  theme_shade((float)fb_w, (float)fb_h);
  theme_panel(x, y, w, h, u, true, false);
  draw_centered(x + w * 0.5f, y + 13 * u, ts, &theme_chrome, title);
  draw_centered(x + w * 0.5f, y + 28 * u, ts, &theme_white, text);
}

/* Menu do hub: ver menu.h. Visual do core/ui/theme: painel de metal, título
 * cromado, visor de dicas. */
#include "menu.h"

#include <math.h>
#include <stdio.h>

#include "input/input.h"
#include "input/touch.h"
#include "ui/i18n.h"
#include "ui/theme.h"
#include "video/video.h"

static const char *const k_key_hint = "SETAS: escolher e mudar   ENTER: confirmar   ESC: voltar";
static const char *const k_pad_hint = "DIRECIONAL: escolher e mudar   A: confirmar   B: voltar";
static const char *const k_touch_hint = "TOQUE: escolher   DE NOVO: mudar   MENU: voltar";

static const char *const k_read_key_hint = "SETAS: virar a página e rolar   ESC: voltar";
static const char *const k_read_pad_hint = "DIRECIONAL: virar a página e rolar   B: voltar";
static const char *const k_read_touch_hint = "TOQUE: avançar   À ESQUERDA: página anterior   MENU: voltar";

static const char *read_hint_text(void) {
  if (touch_used()) return k_read_touch_hint;
  return hub_input_pad_used() ? k_read_pad_hint : k_read_key_hint;
}

static const char *hint_text(void) {
  if (touch_used()) return k_touch_hint;
  return hub_input_pad_used() ? k_pad_hint : k_key_hint;
}

/* Posições do painel, comuns ao desenho e ao toque. A lista rola quando não
 * cabe: first é o primeiro item à vista e rows quantos cabem. */
typedef struct MenuLayout {
  float s, line, pad, x, y, w, h;
  float list_y; /* topo da primeira linha à vista */
  int first, rows;
} MenuLayout;

float ui_scale(int fb_h) {
  float s = floorf((float)fb_h / 270.0f);
  return s < 1.0f ? 1.0f : s;
}

static bool selectable(const MenuItem *it) { return it->kind != MENU_ITEM_HEADER; }

void menu_reset(Menu *m) {
  m->cursor = 0;
  m->first = 0;
  m->touched = false;
  m->reading = NULL;
  while (m->cursor < m->count && !selectable(&m->items[m->cursor])) m->cursor++;
}

static int choice_index(const MenuItem *it, const Options *o) {
  return options_get_choice(o, it->key, it->values, it->def);
}

static int choice_count(const MenuItem *it) {
  int n = 0;
  while (it->values[n]) n++;
  return n;
}

/* --- leitura --------------------------------------------------------------------- */

static int page_count(const MenuPage *pages) {
  int n = 0;
  while (pages[n].title) n++;
  return n;
}

static void turn_page(Menu *m, int step) {
  const int n = page_count(m->reading);
  m->page = (m->page + step + n) % n;
  m->line = m->last_line = 0;
}

static void read_handle(Menu *m, InputAction a) {
  switch (a) {
  case INPUT_ACTION_LEFT: turn_page(m, -1); break;
  case INPUT_ACTION_RIGHT: turn_page(m, 1); break;
  case INPUT_ACTION_UP:
    if (m->line > 0) m->line--;
    break;
  case INPUT_ACTION_DOWN:
    if (m->line < m->last_line) m->line++;
    break;
  case INPUT_ACTION_ACCEPT: /* o que falta da página e, depois, a seguinte */
    if (m->line < m->last_line) m->line = m->last_line;
    else turn_page(m, 1);
    break;
  case INPUT_ACTION_BACK:
  case INPUT_ACTION_MENU:
  case INPUT_ACTION_OPTIONS: m->reading = NULL; break;
  default: break;
  }
}

/* As linhas da página, já quebradas. */
#define PAGE_LINES 96
typedef struct PageLine {
  const TextStyle *style;
  char text[160];
} PageLine;

static int page_lines(const MenuPage *page, float s, float max_w, PageLine *out) {
  int n = 0;
  for (const MenuText *t = page->text; t->text; t++) {
    if (t != page->text && n < PAGE_LINES) out[n++] = (PageLine){&theme_white, ""};
    if (t->label && n < PAGE_LINES) {
      out[n].style = &theme_gold;
      theme_wrap_next(s, &theme_gold, tr(t->label), max_w, out[n].text, sizeof(out[n].text));
      n++;
    }
    for (const char *p = tr(t->text); *p && n < PAGE_LINES; n++) {
      out[n].style = &theme_white;
      p = theme_wrap_next(s, &theme_white, p, max_w, out[n].text, sizeof(out[n].text));
    }
  }
  return n;
}

static void read_draw(Menu *m, int fb_w, int fb_h) {
  static PageLine lines[PAGE_LINES];
  const MenuPage *page = &m->reading[m->page];
  const float s = ui_scale(fb_h), line = video_font_height(s) + 3 * s, pad = 12 * s, title_h = line * 2.2f, foot_h = line * 1.8f;
  const float w = fminf((float)fb_w - 8 * s, 460 * s), x = floorf(((float)fb_w - w) * 0.5f), max_w = w - pad * 2;
  const int count = page_lines(page, s, max_w, lines);
  const int fit = (int)floorf(((float)fb_h - 12 * s - pad * 2 - title_h - foot_h) / line);
  const int rows = fit < 1 ? 1 : fit;
  m->last_line = count > rows ? count - rows : 0;
  if (m->line > m->last_line) m->line = m->last_line;
  /* A mesma altura em todas as páginas que cabem: virar não faz o painel pular. */
  const float h = pad * 2 + title_h + foot_h + line * (float)rows, y = floorf(((float)fb_h - h) * 0.5f), top = y + pad + title_h;

  theme_shade((float)fb_w, (float)fb_h);
  theme_panel(x, y, w, h, s, false, false);
  video_draw_text_styled(x + pad, y + pad + 2 * s, s, &theme_chrome, tr(page->title));
  char number[32];
  snprintf(number, sizeof(number), "< %d/%d >", m->page + 1, page_count(m->reading));
  video_draw_text_styled(x + w - pad - video_text_width_styled(s, &theme_gold, number), y + pad + 2 * s, s, &theme_gold, number);
  theme_bar(x + pad, y + pad + line * 1.45f, max_w, 3 * s, s);
  for (int i = 0; i < rows && m->line + i < count; i++)
    video_draw_text_styled(x + pad, top + line * (float)i, s, lines[m->line + i].style, lines[m->line + i].text);
  const float end = top + line * (float)rows, bob = (theme_ticks() / 300) % 2 ? s : 0;
  if (m->line > 0) theme_arrow_v(x + w * 0.5f, top - 7 * s + bob, 5 * s, -1, 0xFFC040FFu);
  if (m->line < m->last_line) theme_arrow_v(x + w * 0.5f, end + 6 * s - bob, 5 * s, 1, 0xFFC040FFu);
  const float fy = end + 8 * s;
  theme_bar(x + pad, fy, max_w, 3 * s, s);
  theme_hint(x + pad, floorf((fy + 3 * s + y + h - pad - 7 * s) * 0.5f), s, tr(read_hint_text()));
}

/* --- lista ----------------------------------------------------------------------- */

MenuResult menu_handle(Menu *m, InputAction a, const Options *o) {
  MenuResult r = {MENU_EVENT_NONE, NULL, NULL, 0};
  if (m->reading) {
    read_handle(m, a);
    return r;
  }
  if (!m->count) return r;
  const MenuItem *it = &m->items[m->cursor];
  switch (a) {
  case INPUT_ACTION_UP:
  case INPUT_ACTION_DOWN: {
    int step = a == INPUT_ACTION_UP ? -1 : 1;
    int c = m->cursor;
    for (int i = 0; i < m->count; i++) {
      c = (c + step + m->count) % m->count;
      if (selectable(&m->items[c])) break;
    }
    m->cursor = c;
    m->touched = false;
    break;
  }
  case INPUT_ACTION_LEFT:
  case INPUT_ACTION_RIGHT:
  case INPUT_ACTION_ACCEPT:
    if (it->unavailable) break;
    if (it->kind == MENU_ITEM_CHOICE) {
      int n = choice_count(it);
      int cur = choice_index(it, o);
      int next = (cur + (a == INPUT_ACTION_LEFT ? n - 1 : 1)) % n;
      r.event = MENU_EVENT_CHANGED;
      r.changed_key = it->key;
      r.changed_value = it->values[next];
    } else if (it->kind == MENU_ITEM_ACTION && a == INPUT_ACTION_ACCEPT) {
      r.event = MENU_EVENT_ACTION;
      r.action = it->action;
    } else if (it->kind == MENU_ITEM_READ && a != INPUT_ACTION_LEFT) {
      m->reading = it->pages;
      m->page = m->line = m->last_line = 0;
    }
    break;
  case INPUT_ACTION_BACK:
  case INPUT_ACTION_MENU:
    r.event = MENU_EVENT_BACK;
    break;
  default:
    break;
  }
  return r;
}

static void layout(Menu *m, int fb_w, int fb_h, MenuLayout *L) {
  float s = ui_scale(fb_h), line, pad, w, title_h, foot_h;
  /* A escala só diminui se a largura não couber; a altura rola. */
  for (;;) {
    line = video_font_height(s) + 5 * s;
    pad = 12 * s;
    title_h = line * 2.0f;
    foot_h = line * 1.6f;
    float label_w = video_text_width_styled(s, &theme_chrome, tr(m->title)), value_w = 0, help_w = 0;
    for (int i = 0; i < m->count; i++) {
      const MenuItem *it = &m->items[i];
      float lw = video_text_width_styled(s, &theme_white, tr(it->label)) + 12 * s;
      if (lw > label_w) label_w = lw;
      if (it->help) {
        float hw = video_text_width_styled(s, &theme_dim, tr(it->help)) + pad * 2;
        if (hw > help_w) help_w = hw;
      }
      if (it->kind == MENU_ITEM_CHOICE)
        for (int k = 0; it->labels[k]; k++) {
          float vw = video_text_width_styled(s, &theme_white, tr(it->labels[k]));
          if (vw > value_w) value_w = vw;
        }
    }
    w = label_w + value_w + pad * 2 + 48 * s;
    if (w < help_w) w = help_w;
    if (m->notice) {
      float nw = video_text_width_styled(s, &theme_ok, m->notice) + pad * 2;
      if (w < nw) w = nw;
    }
    for (int k = 0; k < 3; k++) {
      const char *const hints[3] = {k_key_hint, k_pad_hint, k_touch_hint};
      float hint_w = theme_hint_width(s, tr(hints[k])) + pad * 2;
      if (w < hint_w) w = hint_w;
    }
    if (s <= 1.0f || w <= (float)fb_w - 16 * s) break;
    s -= 1.0f;
  }
  if (w > (float)fb_w - 8) w = (float)fb_w - 8;
  float margin = 6 * s;
  float avail = (float)fb_h - margin * 2 - pad * 2 - title_h - foot_h;
  int rows = (int)floorf(avail / line);
  if (rows < 1) rows = 1;
  if (rows > m->count) rows = m->count;
  float h = pad * 2 + title_h + foot_h + line * (float)rows;
  int first = 0;
  if (rows < m->count) {
    /* Folga de uma linha (o título da seção acima, o item seguinte), se
     * couber e o cursor não veio de um toque. */
    int keep = m->touched || rows < 3 ? 0 : 1;
    first = m->first;
    if (m->cursor - keep < first) first = m->cursor - keep;
    if (m->cursor + keep > first + rows - 1) first = m->cursor + keep - rows + 1;
    if (first > m->count - rows) first = m->count - rows;
    if (first < 0) first = 0;
  }
  m->first = first;
  L->s = s;
  L->line = line;
  L->pad = pad;
  L->w = w;
  L->h = h;
  L->x = floorf(((float)fb_w - w) * 0.5f);
  L->y = floorf(((float)fb_h - h) * 0.5f);
  L->list_y = L->y + pad + title_h;
  L->first = first;
  L->rows = rows;
}

MenuResult menu_pointer(Menu *m, float px, float py, const Options *o, int fb_w, int fb_h) {
  MenuResult r = {MENU_EVENT_NONE, NULL, NULL, 0};
  if (m->reading) {
    read_handle(m, px < (float)fb_w / 3.0f ? INPUT_ACTION_LEFT : INPUT_ACTION_ACCEPT);
    return r;
  }
  MenuLayout L;
  layout(m, fb_w, fb_h, &L);
  if (px < L.x || px >= L.x + L.w || py < L.list_y || py >= L.list_y + L.line * (float)L.rows) return r;
  int i = L.first + (int)floorf((py - L.list_y) / L.line);
  if (i < 0 || i >= m->count || !selectable(&m->items[i])) return r;
  if (i != m->cursor) {
    m->cursor = i;
    m->touched = true;
    return r;
  }
  /* Item já escolhido: confirma a ação ou passa para o próximo valor. */
  return menu_handle(m, INPUT_ACTION_ACCEPT, o);
}

void menu_draw(Menu *m, const Options *o, int fb_w, int fb_h) {
  if (m->reading) {
    read_draw(m, fb_w, fb_h);
    return;
  }
  MenuLayout L;
  layout(m, fb_w, fb_h, &L);
  float s = L.s, line = L.line, pad = L.pad, x = L.x, y = L.y, w = L.w, h = L.h;
  float text_dy = floorf((line - 7 * s) * 0.5f);

  theme_shade((float)fb_w, (float)fb_h);
  theme_panel(x, y, w, h, s, false, false);
  video_draw_text_styled(x + pad, y + pad + 2 * s, s, &theme_chrome, tr(m->title));
  theme_bar(x + pad, y + pad + L.line * 1.35f, w - pad * 2, 3 * s, s);

  const char *hint = NULL, *help = NULL;
  uint32_t t = theme_ticks();
  for (int k = 0; k < L.rows; k++) {
    int i = L.first + k;
    const MenuItem *it = &m->items[i];
    bool sel = i == m->cursor;
    float row_y = L.list_y + line * (float)k, ty = row_y + text_dy;
    if (it->kind == MENU_ITEM_HEADER) {
      video_draw_text_styled(x + pad, ty, s, &theme_gold, tr(it->label));
      float lw = video_text_width_styled(s, &theme_gold, tr(it->label)) + 6 * s;
      video_fill_rect(x + pad + lw, ty + 3 * s, w - pad * 2 - lw, s, 0xFFB02860u);
      continue;
    }
    if (sel) {
      video_fill_rect_v(x + pad - 4 * s, row_y, w - pad * 2 + 8 * s, line - s, 0x3A9CF0B0u, 0x1848B8B0u);
      video_fill_rect(x + pad - 4 * s, row_y, w - pad * 2 + 8 * s, s, 0xC8F0FFA0u);
      /* Seta piscando antes do item. */
      if ((t / 250) % 2) video_draw_text_styled(x + pad, ty, s, &theme_gold, ">");
      hint = tr(it->unavailable);
      help = tr(it->help);
    }
    const TextStyle *st = it->unavailable ? &theme_dim : &theme_white;
    video_draw_text_styled(x + pad + 12 * s, ty, s, st, tr(it->label));
    if (it->kind == MENU_ITEM_READ) {
      const char *v = tr("Ler");
      const TextStyle *vs = sel ? &theme_lcd_text : &theme_gold;
      video_draw_text_styled(x + w - pad - video_text_width_styled(s, vs, v), ty, s, vs, v);
    }
    if (it->kind == MENU_ITEM_CHOICE) {
      const char *v = tr(it->labels[choice_index(it, o)]);
      float vw = video_text_width_styled(s, st, v);
      float vx = x + w - pad - vw - (sel ? 12 * s : 0);
      video_draw_text_styled(vx, ty, s, sel && !it->unavailable ? &theme_lcd_text : st, v);
      if (sel && !it->unavailable) {
        video_draw_text_styled(vx - 12 * s, ty, s, &theme_gold, "<");
        video_draw_text_styled(x + w - pad - 6 * s, ty, s, &theme_gold, ">");
      }
    }
  }
  /* Setas de rolagem, balançando, entre o título e a lista e entre a lista
   * e o rodapé. */
  float bob = (t / 300) % 2 ? s : 0, list_end = L.list_y + line * (float)L.rows;
  if (L.first > 0) theme_arrow_v(x + w * 0.5f, L.list_y - 7 * s + bob, 5 * s, -1, 0xFFC040FFu);
  if (L.first + L.rows < m->count) theme_arrow_v(x + w * 0.5f, list_end + 7 * s - bob, 5 * s, 1, 0xFFC040FFu);

  float fy = list_end + 8 * s;
  theme_bar(x + pad, fy, w - pad * 2, 3 * s, s);
  float hy = floorf((fy + 3 * s + y + h - pad - 7 * s) * 0.5f);
  if (m->notice) video_draw_text_styled(x + pad, hy, s, m->notice_error ? &theme_error : &theme_ok, m->notice);
  else if (hint) video_draw_text_styled(x + pad, hy, s, &theme_warn, hint);
  else if (help) video_draw_text_styled(x + pad, hy, s, &theme_dim, help);
  else theme_hint(x + pad, hy, s, tr(hint_text()));
}

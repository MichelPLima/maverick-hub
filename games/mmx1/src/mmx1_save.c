/* Salvamento automático do X1: ver mmx1_save.h. */
#include "mmx1_save.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "snes_frame.h"
#include "snes_hooks.h"
#include "util/fs.h"

#define RAM_MODE 0x00D1        /* 0 título e menus, 2 da seleção de fases em diante */
#define RAM_LIVES 0x1F80
#define RAM_STAGE 0x1F7A
#define RAM_SIGMA 0x1F7B       /* fases do Sigma concluídas */
#define RAM_ALL_BOSSES 0x1F7C  /* $40 com os oito chefes vencidos (a senha escreve) */
#define RAM_HADOUKEN 0x1F7E
#define RAM_TANKS 0x1F83       /* 4 sub-tanques: $80 = tem, mais a energia */
#define RAM_WEAPONS 0x1F88     /* 8 armas, 2 bytes cada: bit 6 = tem (chefe vencido) */
#define RAM_BUSTER 0x1F98
#define RAM_UPGRADES 0x1F99    /* bits 0-3 armadura, 4-7 sub-tanques */
#define RAM_MAX_HP 0x1F9A
#define RAM_INTRO 0x1F9B       /* $10 = fase de introdução concluída */
#define RAM_HEARTS 0x1F9C
#define WEAPON_OWNED 0x40

/* Reinício para carregar: no começo da tarefa principal, logo depois de
 * ligar o som ($80853C), o resto é a abertura (logo, título). Desvia para o
 * fim da senha aceita ($80932B: desmonta o título e chama a tela da senha em
 * $809341; depois, $D1 = 2 e a seleção de fases). A tela da senha é pulada e
 * o progresso é escrito no lugar dela. */
#define HOOK_LOGO_BUTTON 0x80863B /* JSR $86AC: botão apertado na abertura? */
#define HOOK_WAIT 0x80810C        /* a tarefa dorme A quadros */
#define LOGO_EXIT 0x808695        /* fim da abertura (o caminho do botão) */
#define HOOK_TITLE 0x8086A9       /* JMP $8C4E: o título */
#define PASSWORD_ACCEPTED 0x80932B
#define HOOK_PASSWORD_SCREEN 0x809341
#define AFTER_PASSWORD_SCREEN 0x809344

#define FILE_MAGIC "maverick-hub mmx1 progresso 1"

typedef struct Progress {
  uint8_t upgrades, hearts, bosses, intro;
} Progress;

static char s_path[1100];
static bool s_auto;
static bool s_pending;      /* carregamento armado: o próximo boot vai para a seleção */
static Progress s_load;     /* o que o carregamento escreve */
static Progress s_last;     /* do quadro anterior */
static bool s_last_valid;   /* s_last é de um quadro com $D1 = 2 */

static Progress read_progress(const uint8_t *r) {
  Progress p;
  p.upgrades = r[RAM_UPGRADES];
  p.hearts = r[RAM_HEARTS];
  p.bosses = 0;
  for (int i = 0; i < 8; i++)
    if (r[RAM_WEAPONS + 2 * i] & WEAPON_OWNED) p.bosses |= (uint8_t)(1u << i);
  p.intro = r[RAM_INTRO] ? 0x10 : 0;
  return p;
}

/* a tem tudo o que b tem? */
static bool contains(const Progress *a, const Progress *b) {
  return (a->upgrades & b->upgrades) == b->upgrades && (a->hearts & b->hearts) == b->hearts &&
         (a->bosses & b->bosses) == b->bosses && (a->intro & b->intro) == b->intro;
}

static bool load_file(Progress *p);

static bool same(const Progress *a, const Progress *b) {
  return a->upgrades == b->upgrades && a->hearts == b->hearts && a->bosses == b->bosses && a->intro == b->intro;
}

/* O que o decodificador da senha escreve ($80F234-$80F2C7), a partir dos
 * mesmos quatro valores. */
static void write_progress(uint8_t *r, const Progress *p) {
  r[RAM_UPGRADES] = p->upgrades;
  memset(r + RAM_TANKS, 0, 4);
  int t = 0;
  for (int bit = 7; bit >= 4; bit--)
    if (p->upgrades & (1u << bit)) r[RAM_TANKS + t++] = 0x80; /* sub-tanque vazio */
  r[RAM_HEARTS] = p->hearts;
  int n = 0;
  for (int i = 0; i < 8; i++) n += (p->hearts >> i) & 1;
  r[RAM_MAX_HP] = (uint8_t)(0x10 + 2 * n);
  r[RAM_ALL_BOSSES] = p->bosses == 0xFF ? 0x40 : 0;
  for (int i = 0; i < 8; i++) r[RAM_WEAPONS + 2 * i] = (p->bosses >> i) & 1 ? WEAPON_OWNED : 0;
  r[RAM_BUSTER] = 0x40;
  r[RAM_HADOUKEN] = 0;
  r[RAM_INTRO] = p->intro;
  r[RAM_LIVES] = 2;
  r[RAM_SIGMA] = 0;
  r[RAM_STAGE] = 0;
}

static bool save_file(const Progress *p) {
  char text[256], tmp[1110];
  int n = snprintf(text, sizeof(text), "%s\nupgrades=%02X\nhearts=%02X\nbosses=%02X\nintro=%02X\n", FILE_MAGIC,
                   p->upgrades, p->hearts, p->bosses, p->intro);
  snprintf(tmp, sizeof(tmp), "%s.tmp", s_path);
  if (!fs_write_all(tmp, text, (size_t)n)) return false;
  return fs_rename(tmp, s_path);
}

static bool load_file(Progress *p) {
  size_t size;
  uint8_t *data = fs_read_all(s_path, &size, 4096);
  if (!data) return false;
  char text[4097];
  memcpy(text, data, size);
  text[size] = 0;
  free(data);
  if (strncmp(text, FILE_MAGIC, strlen(FILE_MAGIC)) != 0) return false;
  unsigned u, h, b, i;
  const char *s = strstr(text, "upgrades="), *t = strstr(text, "hearts="), *v = strstr(text, "bosses="),
             *w = strstr(text, "intro=");
  if (!s || !t || !v || !w || sscanf(s, "upgrades=%x", &u) != 1 || sscanf(t, "hearts=%x", &h) != 1 ||
      sscanf(v, "bosses=%x", &b) != 1 || sscanf(w, "intro=%x", &i) != 1)
    return false;
  p->upgrades = (uint8_t)u;
  p->hearts = (uint8_t)h;
  p->bosses = (uint8_t)b;
  p->intro = i ? 0x10 : 0;
  return true;
}

static bool on_wait(SnesHookCpu *c, void *user) {
  (void)user;
  if (s_pending) snes_hook_set_a8(c, 1);
  return false;
}

static bool on_logo(SnesHookCpu *c, void *user) {
  (void)user;
  if (!s_pending) return false;
  snes_hook_jump(c, LOGO_EXIT);
  return true;
}

static bool on_boot(SnesHookCpu *c, void *user) {
  (void)user;
  if (!s_pending) return false;
  snes_hook_jump(c, PASSWORD_ACCEPTED);
  return true;
}

static bool on_password_screen(SnesHookCpu *c, void *user) {
  (void)user;
  if (!s_pending) return false;
  s_pending = false;
  write_progress(snes_frame_wram(), &s_load);
  snes_hook_jump(c, AFTER_PASSWORD_SCREEN);
  return true;
}

void mmx1_save_init(const char *path) {
  snprintf(s_path, sizeof(s_path), "%s", path);
  s_pending = false;
  s_last_valid = false;
  snes_hooks_add(HOOK_WAIT, on_wait, NULL);
  snes_hooks_add(HOOK_LOGO_BUTTON, on_logo, NULL);
  snes_hooks_add(HOOK_TITLE, on_boot, NULL);
  snes_hooks_add(HOOK_PASSWORD_SCREEN, on_password_screen, NULL);
}

void mmx1_save_set_auto(bool on) { s_auto = on; }

bool mmx1_save_exists(void) {
  Progress p;
  return s_path[0] && load_file(&p);
}

static int bits(unsigned v) {
  int n = 0;
  for (; v; v >>= 1) n += v & 1;
  return n;
}

bool mmx1_save_summary(Mmx1SaveSummary *out) {
  Progress p;
  if (!s_path[0] || !load_file(&p)) return false;
  out->bosses = bits(p.bosses);
  out->hearts = bits(p.hearts);
  out->tanks = bits(p.upgrades >> 4);
  out->armor = bits(p.upgrades & 0x0F);
  return true;
}

bool mmx1_save_after_frame(void) {
  const uint8_t *r = snes_frame_wram();
  if (!r) return false;
  /* Só com $D1 = 2 (seleção de fases e fases) nos dois quadros: o jogo novo
   * zera o progresso e a senha o escreve com $D1 = 0, e isso não é gravado. */
  if (r[RAM_MODE] != 2) {
    s_last_valid = false;
    return false;
  }
  Progress p = read_progress(r);
  bool changed = s_last_valid && !same(&p, &s_last);
  s_last = p;
  s_last_valid = true;
  if (!changed || !s_auto || !s_path[0]) return false;
  /* Um jogo novo (ou outra senha) não apaga o progresso que tinha mais
   * coisa: o arquivo anterior vira .bak antes de ser trocado. */
  Progress old;
  if (load_file(&old) && !contains(&p, &old)) {
    char bak[1110];
    snprintf(bak, sizeof(bak), "%s.bak", s_path);
    fs_copy_file(s_path, bak);
  }
  if (!save_file(&p)) {
    fprintf(stderr, "mmx1: não deu para gravar o salvamento em %s\n", s_path);
    return false;
  }
  fprintf(stderr, "mmx1: progresso gravado (armadura/sub-tanques %02X, corações %02X, chefes %02X)\n", p.upgrades,
          p.hearts, p.bosses);
  return true;
}

bool mmx1_save_load(void) {
  if (!s_path[0] || !load_file(&s_load)) return false;
  s_pending = true;
  s_last_valid = false;
  return true;
}

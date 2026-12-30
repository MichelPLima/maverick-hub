/* Ver mmx6_nightmare.h. */
#include "mmx6_nightmare.h"

#include "mmx6_ram.h"

#define EFFECTS (X6_ENGINE + 0x168u) /* u8 por fase: o efeito guardado para ela */
#define CURRENT (X6_ENGINE + 0x43Au) /* o da fase em andamento: os objetos do efeito o consultam ao nascer */
#define WEAPONS (X6_ENGINE + 0x60u)  /* u8: um bit por arma, na ordem das fases */
#define STAGE_COUNT 8u
#define EFFECT_DARK 8u

static bool s_enabled;
static Mmx6NightmareWhen s_when;
static uint32_t s_notice; /* quadros que o aviso do começo ainda fica */

void mmx6_nightmare_set_enabled(bool enabled) { s_enabled = enabled; }
void mmx6_nightmare_set_when(Mmx6NightmareWhen when) { s_when = when; }

static bool awake(const Psx *p, uint8_t effect) {
  if (!effect || effect > STAGE_COUNT || s_when == MMX6_NIGHTMARE_NEVER) return false;
  return s_when == MMX6_NIGHTMARE_ALWAYS || (xps_u8(p, WEAPONS) >> (effect - 1u) & 1u);
}

/* Uma das oito fases. As áreas secretas (X6_STAGE_SECRET em diante) seguem com
 * o efeito da fase de onde se vem. */
static bool in_stage(const Psx *p) {
  const uint8_t stage = xps_u8(p, X6_STAGE);
  return stage >= 1u && stage <= STAGE_COUNT;
}

/* --- o efeito da fase ------------------------------------------------------------ */

#define FN_STAGE_START 0x8001E1BCu /* começa, volta da morte ou passa uma porta */
#define NOTICE_FRAMES 360u

static PsxBlockFn s_stage_start;

static void on_stage_start(Psx *p) {
  if (s_enabled && in_stage(p)) {
    const uint8_t effect = xps_u8(p, EFFECTS + xps_u8(p, X6_STAGE));
    psx_wr8(p, CURRENT, awake(p, effect) ? effect : 0u, 0);
    if (effect && !xps_u8(p, X6_ENGINE + X6_GAME_RESUME)) s_notice = NOTICE_FRAMES;
  }
  xps_original(p, s_stage_start);
}

/* --- almas em dobro -------------------------------------------------------------- */

/* As duas maneiras de pegar uma alma, logo depois de somada: a volta da chamada
 * do som. */
#define SOUL_TOUCHED 0x800409ACu  /* s0: a alma */
#define SOUL_ABSORBED 0x80042998u /* s1: a alma */
#define SOUL_WORTH 0x8Au
#define SOULS (X6_ENGINE + 0xD2u) /* u16 do X e, em seguida, do Zero */
#define SOULS_MAX 9999u

static void once_more(Psx *p, uint32_t soul) {
  if (!s_enabled || !(in_stage(p) || xps_u8(p, X6_STAGE) >= X6_STAGE_SECRET) || !xps_u8(p, CURRENT)) return;
  const uint32_t at = SOULS + (xps_u8(p, X6_PLAYER + 2) ? 2u : 0u), total = xps_u16(p, at) + xps_u16(p, soul + SOUL_WORTH);
  psx_wr16(p, at, total > SOULS_MAX ? SOULS_MAX : total, 0);
}

static PsxBlockFn s_soul_touched, s_soul_absorbed;

static void on_soul_touched(Psx *p) {
  once_more(p, p->r[16]);
  xps_original(p, s_soul_touched);
}
static void on_soul_absorbed(Psx *p) {
  once_more(p, p->r[17]);
  xps_original(p, s_soul_absorbed);
}

/* --- escuro ---------------------------------------------------------------------- */

#define FN_FRAME 0x800293CCu /* a cada quadro de jogo */
/* No código da fase: 16 tons (15 bits), do claro ao escuro, que o efeito tira
 * da imagem. No original vão até 15 de 31, e as cores escuras somem. */
#define DARK_TONES 16u
#define DARK_TONE 0x421u /* 1 em cada cor */
#define DARK_ORIGINAL 15u
#define DARK_REFORM 4u /* os quatro pedaços do escuro se sobrepõem e somam */
#define DARK_RAY_ARROW 1u
#define DARK_STEP 3u /* quadros por tom, ao trocar de arma */
#define PLAYER_WEAPON 0x93u

static const struct {
  uint8_t stage, area;
  uint32_t tones;
} k_dark[] = {{1, 0, 0x800F7784u}, {6, 0, 0x800F63CCu}, {0x13, 0, 0x800EFE74u}, {0x15, 1, 0x800F00CCu}};

static void set_dark(Psx *p, uint32_t tones) {
  /* a tabela é a que se conhece, com qualquer escuro máximo? */
  uint32_t last = 0;
  for (uint32_t i = 0; i < DARK_TONES; i++) {
    const uint32_t tone = xps_u16(p, tones + i * 2u);
    if (tone % DARK_TONE || tone / DARK_TONE > i || tone / DARK_TONE < last) return;
    last = tone / DARK_TONE;
  }
  uint32_t want = DARK_ORIGINAL;
  if (s_enabled) want = !xps_u8(p, X6_PLAYER + 2) && xps_u8(p, X6_PLAYER + PLAYER_WEAPON) == EFFECT_DARK ? DARK_RAY_ARROW : DARK_REFORM;
  if (last == want || xps_u32(p, X6_FRAME_COUNTER) % DARK_STEP) return;
  last = last < want ? last + 1u : last - 1u;
  for (uint32_t i = 0; i < DARK_TONES; i++) psx_wr16(p, tones + i * 2u, i * last / DARK_ORIGINAL * DARK_TONE, 0);
}

static PsxBlockFn s_frame;

static void on_frame(Psx *p) {
  if (s_notice) s_notice--;
  if (xps_u8(p, X6_ENGINE) == X6_PLAYING && xps_u8(p, CURRENT) == EFFECT_DARK)
    for (size_t i = 0; i < sizeof(k_dark) / sizeof(k_dark[0]); i++)
      if (k_dark[i].stage == xps_u8(p, X6_STAGE) && k_dark[i].area == xps_u8(p, X6_AREA)) set_dark(p, k_dark[i].tones);
  xps_original(p, s_frame);
}

/* --- o que mostrar --------------------------------------------------------------- */

/* Na escolha de fase: 4 enquanto o cursor anda, e qual das oito é. */
#define SELECT_STEP (X6_ENGINE + 1u)
#define SELECT_CURSOR (X6_ENGINE + 0x27u)
#define SELECT_MOVING 4u

bool mmx6_nightmare_state(const Psx *p, Mmx6NightmareState *out) {
  static const uint8_t k_order[STAGE_COUNT] = {1, 6, 7, 2, 3, 8, 4, 5};
  if (!s_enabled) return false;
  const uint8_t stage = xps_u8(p, X6_STAGE);
  if (stage == X6_STAGE_SELECT) {
    const uint8_t cursor = xps_u8(p, SELECT_CURSOR);
    if (xps_u8(p, X6_ENGINE) != 4u || xps_u8(p, SELECT_STEP) != SELECT_MOVING || cursor >= STAGE_COUNT) return false;
    out->selecting = true;
    out->stage = k_order[cursor];
  } else {
    if (!s_notice || !in_stage(p) || xps_u8(p, X6_ENGINE) != X6_PLAYING) return false;
    out->selecting = false;
    out->stage = stage;
  }
  out->effect = xps_u8(p, EFFECTS + out->stage);
  out->awake = awake(p, out->effect);
  out->off = s_when == MMX6_NIGHTMARE_NEVER;
  return out->effect && out->effect <= STAGE_COUNT;
}

void mmx6_nightmare_install(PsxBlockFn *table) {
  xps_hook(table, FN_STAGE_START, on_stage_start, &s_stage_start);
  xps_hook(table, SOUL_TOUCHED, on_soul_touched, &s_soul_touched);
  xps_hook(table, SOUL_ABSORBED, on_soul_absorbed, &s_soul_absorbed);
  xps_hook(table, FN_FRAME, on_frame, &s_frame);
}

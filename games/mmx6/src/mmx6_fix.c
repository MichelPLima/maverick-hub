/* Ver mmx6_fix.h. */
#include "mmx6_fix.h"

#include <string.h>

#include "mmx6_ram.h"

const char *const mmx6_fix_names[MMX6_FIX_COUNT + 1] = {"reploids", "exit", "lives", "parts", "maps", "press", "dive", "shield", NULL};

static uint32_t s_mask;

static bool on(Mmx6Fix fix) { return (s_mask >> fix & 1u) != 0; }

void mmx6_fix_set(uint32_t mask) { s_mask = mask; }

bool mmx6_fix_parse(const char *text, uint32_t *mask) {
  *mask = 0;
  if (strcmp(text, "all") == 0) {
    *mask = (1u << MMX6_FIX_COUNT) - 1u;
    return true;
  }
  do {
    const size_t n = strcspn(text, ",");
    int i = 0;
    while (mmx6_fix_names[i] && (strlen(mmx6_fix_names[i]) != n || strncmp(mmx6_fix_names[i], text, n) != 0)) i++;
    if (!mmx6_fix_names[i]) return false;
    *mask |= 1u << i;
    text += n + (text[n] == ',');
  } while (*text);
  return true;
}

/* --- Reploids -------------------------------------------------------------------- */

#define FN_STAGE_LOAD 0x8001E914u  /* estado 8: carrega a fase (a0: partida) */
#define FN_STAGE_START 0x8001E1BCu /* estado 9: começa, volta da morte ou passa uma porta */
#define FN_SELECT_LOAD 0x8001E8CCu /* estado 3: carrega a escolha de fase */

/* O jogo anota para sempre quem morreu ou foi infectado. Dentro da mesma vida
 * a anotação fica (o relatório da fase conta com ela); quando a fase recomeça,
 * o Reploid está lá de novo. */
static void forget_lost(Psx *p) {
  for (uint32_t i = 0; i < X6_REPLOID_COUNT / 2; i++) {
    const uint32_t at = X6_ENGINE + X6_GAME_REPLOIDS + i;
    const uint8_t was = xps_u8(p, at);
    uint8_t now = was;
    for (int half = 0; half < 8; half += 4) {
      const int state = was >> half & 0xF;
      if (state == X6_REPLOID_DEAD || state == X6_REPLOID_LOST) now &= (uint8_t)~(0xF << half);
    }
    if (now != was) psx_wr8(p, at, now, 0);
  }
}

/* --- vidas ----------------------------------------------------------------------- */

/* O mesmo número que o jogo dá depois do Continue. Quem tem mais não perde. */
static void refill_lives(Psx *p) {
  const int standard = xps_u16(p, X6_ENGINE + X6_GAME_ITEMS) & 0x8000u ? 4 : 2;
  if (xps_s8(p, X6_ENGINE + X6_GAME_LIVES) < standard) psx_wr8(p, X6_ENGINE + X6_GAME_LIVES, (uint32_t)standard, 0);
}

static PsxBlockFn s_stage_load, s_stage_start, s_select_load;

static void on_stage_load(Psx *p) {
  /* antes do original, que copia os estados para o relatório comparar */
  if (on(MMX6_FIX_REPLOIDS)) forget_lost(p);
  /* trecho 1 em diante é a mesma fase; as áreas secretas também */
  if (on(MMX6_FIX_LIVES) && xps_u8(p, X6_STAGE) < X6_STAGE_SECRET && !xps_u8(p, X6_AREA)) refill_lives(p);
  xps_original(p, s_stage_load);
}

static void on_stage_start(Psx *p) {
  if (on(MMX6_FIX_REPLOIDS) && !xps_u8(p, X6_ENGINE + X6_GAME_RESUME)) forget_lost(p);
  xps_original(p, s_stage_start);
}

static void on_select_load(Psx *p) {
  if (on(MMX6_FIX_REPLOIDS)) forget_lost(p);
  xps_original(p, s_select_load);
}

/* --- sair da fase ---------------------------------------------------------------- */

#define PAUSE_READY 0x800331FCu /* fim da rotina que monta a pausa (s0) */
#define PAUSE_EXIT 0x26u        /* o botão Exit Stage aparece */

/* O original só mostra o botão em fase já vencida. Na introdução não há para
 * onde sair. */
static void on_pause_ready(Psx *p) {
  const uint8_t stage = xps_u8(p, X6_STAGE);
  if (on(MMX6_FIX_EXIT) && stage != X6_STAGE_INTRO && stage != X6_STAGE_SCENE && (stage < X6_STAGE_SELECT || stage > X6_STAGE_REPORT))
    psx_wr8(p, p->r[16] + PAUSE_EXIT, 1, 0);
}
static PsxBlockFn s_pause_ready;
static void on_pause(Psx *p) {
  on_pause_ready(p);
  xps_original(p, s_pause_ready);
}

/* --- espaços de peça ------------------------------------------------------------- */

#define OVERLAY_LOADED 0x80013E8Cu /* a carga da fase acabou de esperar o CD */
#define PART_SLOTS 0x800F0ED4u     /* na escolha de fase: espaços por rank, de UH a D */

static PsxBlockFn s_loaded;

static void on_loaded(Psx *p) {
  static const uint8_t k_slots[8] = {4, 3, 2, 2, 1, 0, 0, 0};
  if (on(MMX6_FIX_PARTS) && xps_u8(p, X6_STAGE) == X6_STAGE_SELECT) {
    bool known = true;
    for (uint32_t i = 0; i < 8; i++) known = known && xps_u8(p, PART_SLOTS + i) == k_slots[i];
    for (uint32_t i = 0; known && i < 8; i++)
      if (!k_slots[i]) psx_wr8(p, PART_SLOTS + i, 1, 0);
  }
  xps_original(p, s_loaded);
}

/* --- mapas ----------------------------------------------------------------------- */

#define FN_RESET_MAP 0x80017E24u /* a cada começo e recomeço: refaz o cenário a partir da cópia */

/* Um retângulo de uma tela, em blocos. from_screen 0: tira os espinhos dele;
 * senão, copia para lá um pedaço igual de outra tela da mesma fase. */
typedef struct MapEdit {
  uint8_t stage, screen, x, y, w, h;
  uint8_t from_screen, from_x, from_y;
} MapEdit;

static const MapEdit k_edits[] = {
    /* Secret Lab 1, a torre em zigue-zague: a ponta de cada prateleira tinha
     * espinhos, e sem Jumper ou Ice Burst não havia onde se agarrar. A parede de
     * espinhos do fundo continua lá. */
    {0x10, 0x5A, 2, 0, 1, 4, 0, 0, 0},
    {0x10, 0x51, 1, 9, 1, 3, 0, 0, 0},
    {0x10, 0x51, 2, 3, 1, 3, 0, 0, 0},
    {0x10, 0x47, 1, 12, 1, 3, 0, 0, 0},
    {0x10, 0x47, 2, 6, 1, 3, 0, 0, 0},
    /* Secret Lab 2, segundo trecho: vão de 14 blocos com um pilar no meio, só
     * com dash no ar. Vai para baixo do pilar a plataforma pequena da tela
     * anterior (a primeira linha é só a borda, sem colisão). */
    {0x12, 0x3E, 6, 4, 4, 3, 0x3D, 4, 4},
};

static uint32_t block_at(const Psx *p, uint32_t screen, uint32_t x, uint32_t y) {
  return xps_u32(p, X6_MAP_COPY) + screen * X6_SCREEN_SIZE + (y * X6_SCREEN_BLOCKS + x) * 2;
}
static uint8_t block_kind(const Psx *p, uint32_t at) {
  return xps_u8(p, xps_u32(p, XPS_SP_TILE_ATTRS) + (xps_u16(p, at) & 0x3FFFu) * 4);
}

/* O cenário é o que a correção espera? Não, se ela já foi feita ou se um mod
 * mudou a fase. */
static bool edit_fits(const Psx *p, const MapEdit *e) {
  if (!e->from_screen) return block_kind(p, block_at(p, e->screen, e->x, e->y)) == X6_BLOCK_SPIKE;
  for (uint32_t y = 0; y < e->h; y++)
    for (uint32_t x = 0; x < e->w; x++)
      if (xps_u16(p, block_at(p, e->screen, e->x + x, e->y + y)) ||
          !xps_u16(p, block_at(p, e->from_screen, e->from_x + x, e->from_y + y)) ||
          (y == e->h - 1u && block_kind(p, block_at(p, e->from_screen, e->from_x + x, e->from_y + y)) != X6_BLOCK_SOLID))
        return false;
  return true;
}

static PsxBlockFn s_reset_map;

static void on_reset_map(Psx *p) {
  const uint8_t stage = xps_u8(p, X6_STAGE);
  for (size_t i = 0; on(MMX6_FIX_MAPS) && i < sizeof(k_edits) / sizeof(k_edits[0]); i++) {
    const MapEdit *e = &k_edits[i];
    if (e->stage != stage || xps_u8(p, X6_AREA) || !edit_fits(p, e)) continue;
    for (uint32_t y = 0; y < e->h; y++)
      for (uint32_t x = 0; x < e->w; x++) {
        const uint16_t block = e->from_screen ? xps_u16(p, block_at(p, e->from_screen, e->from_x + x, e->from_y + y)) : 0;
        const uint32_t at = block_at(p, e->screen, e->x + x, e->y + y);
        psx_wr8(p, at, block & 0xFFu, 0);
        psx_wr8(p, at + 1, block >> 8, 0);
      }
  }
  xps_original(p, s_reset_map);
}

/* --- prensa ---------------------------------------------------------------------- */

#define FN_CROUCH 0x80035D38u /* ação 0x1A: agachado (a0: jogador) */
#define PRESS 0x800C4778u     /* o teto que desce: ligado, tipo */
#define PRESS_KIND 2u
#define BUTTON_DOWN 8u
/* As caixas do jogador em pé: metade da altura e quanto ficam abaixo do centro. */
#define STAND_HALF 19
#define STAND_LOW_X 2
#define STAND_LOW_ZERO 3
#define PRESS_SLACK 3 /* o que a prensa desce enquanto ele levanta */

/* Altura do teto que desce, em pixels do mapa, com a mesma conta do jogo
 * (0x80046E14): a camada 1 é a prensa, e cada trecho tem o seu ponto zero.
 * false: não há prensa aqui. */
static bool press_ceiling(const Psx *p, int *y) {
  if (xps_u8(p, PRESS) != 1 || xps_u8(p, PRESS + 1) != PRESS_KIND) return false;
  const int stage = xps_u8(p, X6_STAGE), point = xps_u8(p, X6_ENGINE + X6_GAME_POINT);
  const int x = xps_s16(p, X6_PLAYER + X6_PLAYER_X);
  int zero = -1;
  if (stage >= X6_STAGE_SECRET) {
    if (point == 0 && x < 0xB50) zero = 0xF0;
  } else if (stage == 4 && xps_u8(p, X6_AREA)) {
    if (point != 1 && x < 0x10A1) zero = 0xF0;
  } else if (stage == 4) {
    if (xps_s16(p, X6_PLAYER + X6_PLAYER_Y) >= 0x500) return false;
    if (point == 0 && x < 0x1381) zero = 0x100;
    if (point == 1 && x < 0x13C1) zero = 0x2E0;
  } else if (point == 2) {
    if (x >= 0x741 && x < 0x780) zero = 0x7D1;
    if (x >= 0x900 && x < 0xEC1) zero = 0x811;
    if (x >= 0x1090 && x < 0x1781) zero = 0x831;
  }
  if (zero < 0) return false;
  *y = xps_s16(p, X6_LAYERS + 0xE) - xps_s16(p, X6_LAYERS + XPS_LAYER_SIZE + 0xE) + zero;
  return true;
}

static PsxBlockFn s_crouch;

/* Agachado cabe em vãos em que em pé não cabe, e levantar ali esmaga na hora.
 * Enquanto não couber em pé, é como se o baixo continuasse apertado. */
static void on_crouch(Psx *p) {
  int ceiling;
  if (on(MMX6_FIX_PRESS) && p->r[4] == X6_PLAYER && press_ceiling(p, &ceiling)) {
    const int low = xps_u8(p, X6_PLAYER + 2) ? STAND_LOW_ZERO : STAND_LOW_X;
    if (xps_s16(p, X6_PLAYER + X6_PLAYER_Y) + low - STAND_HALF <= ceiling + PRESS_SLACK) {
      const uint8_t held = xps_u8(p, X6_PLAYER + X6_PLAYER_HELD);
      psx_wr8(p, X6_PLAYER + X6_PLAYER_HELD, held | BUTTON_DOWN, 0);
    }
  }
  xps_original(p, s_crouch);
}

/* --- Sentsuizan ------------------------------------------------------------------ */

#define PLAYER_ACTION 0x800350D4u /* no quadro do jogador (s0), logo antes da rotina da ação */
#define ACTION_DIVE 0x39u
#define DIVE_DOWN 1u              /* parte da ação: descendo */
#define FN_ACTION_END 0x8003B114u /* a0: jogador; volta a ficar parado ou a cair */
#define BUTTON_ATTACK 0x10u
#define PLAYER_SPEED_Y 0x24u /* 16.16; negativa desce */

static PsxBlockFn s_player_action;

/* Cima com ataque no pulo vira um mergulho até o chão ou até o buraco, e no
 * original não há como desistir. Soltando o ataque, termina como quando bate
 * numa parede: o Zero volta a cair. A velocidade da descida continua, senão
 * apertar sem parar o deixaria flutuando.
 * O gancho fica aqui, e não na rotina do mergulho, porque ela só está na
 * memória com o Zero, e o hub descarta ganchos em rotinas ausentes. */
static void on_player_action(Psx *p) {
  if (on(MMX6_FIX_DIVE) && p->r[16] == X6_PLAYER && xps_u8(p, X6_PLAYER + 2) == 1 && xps_u8(p, X6_PLAYER + 5) == ACTION_DIVE &&
      xps_u8(p, X6_PLAYER + X6_PLAYER_PHASE) == DIVE_DOWN && !xps_u8(p, X6_PLAYER + 0xD3) && !xps_u8(p, X6_PLAYER + 0x89) &&
      !(xps_u8(p, X6_PLAYER + X6_PLAYER_HELD) & BUTTON_ATTACK)) {
    const uint32_t fall = xps_u32(p, X6_PLAYER + PLAYER_SPEED_Y);
    psx_wr8(p, X6_PLAYER + 0x7A, 0, 0); /* direção presa */
    psx_wr8(p, X6_PLAYER + 0x8E, 0, 0); /* golpe em andamento */
    p->r[4] = X6_PLAYER;
    xps_call(p, FN_ACTION_END, NULL, PLAYER_ACTION);
    psx_wr32(p, X6_PLAYER + PLAYER_SPEED_Y, fall, 0);
  }
  xps_original(p, s_player_action);
}

/* --- Guard Shell ----------------------------------------------------------------- */

#define FN_TOUCH 0x8002D868u     /* a0 encostou em a1? */
#define FROM_ENEMY_HIT 0x80031520u /* quem chama: tiros do jogador contra um inimigo */
#define SHOT_SHELL 7u
#define HIT_NONE 2u /* na tabela do inimigo: o golpe não faz nada */

static PsxBlockFn s_touch;

/* O inimigo guarda o último golpe que levou (+0x65) para não levar o mesmo a
 * cada quadro. O escudo encostado não faz dano, mas apaga essa marca, e o sabre
 * volta a acertar em todos os quadros. Aqui o contato sem efeito não conta. */
static void on_touch(Psx *p) {
  if (on(MMX6_FIX_SHIELD) && p->r[31] == FROM_ENEMY_HIT && xps_u8(p, p->r[4] + 1) == SHOT_SHELL &&
      xps_u8(p, xps_u32(p, p->r[5] + 0x58) + SHOT_SHELL * 2) == HIT_NONE) {
    p->r[2] = 0;
    p->pc = p->r[31];
    return;
  }
  xps_original(p, s_touch);
}

void mmx6_fix_install(PsxBlockFn *table) {
  xps_hook(table, FN_STAGE_LOAD, on_stage_load, &s_stage_load);
  xps_hook(table, FN_STAGE_START, on_stage_start, &s_stage_start);
  xps_hook(table, FN_SELECT_LOAD, on_select_load, &s_select_load);
  xps_hook(table, PAUSE_READY, on_pause, &s_pause_ready);
  xps_hook(table, OVERLAY_LOADED, on_loaded, &s_loaded);
  xps_hook(table, FN_RESET_MAP, on_reset_map, &s_reset_map);
  xps_hook(table, FN_CROUCH, on_crouch, &s_crouch);
  xps_hook(table, PLAYER_ACTION, on_player_action, &s_player_action);
  xps_hook(table, FN_TOUCH, on_touch, &s_touch);
}

/* Ver mmx6_fix.h. */
#include "mmx6_fix.h"

#include <string.h>

#include "mmx6_ram.h"

const char *const mmx6_fix_names[MMX6_FIX_COUNT + 1] = {"reploids", "exit", "lives", "parts", "maps", "press", "dive", "shield", "blade", "falcon", "errors", "voices", "title", "fades", NULL};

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

/* --- nível dos chefes ------------------------------------------------------------ */

#define BOSS_LEVELS 0x80071D80u /* por rank, de UH a D: 3 3 2 1 0 0 0 0 */

/* Cada chefe calcula o seu nível pelo rank, menos o High Max e o Illumina, que
 * usam o que sobrou do chefe anterior, ou zero depois de carregar um jogo. */
static void set_boss_level(Psx *p) {
  const uint8_t rank = xps_u8(p, X6_ENGINE + X6_GAME_RANK + (xps_u8(p, X6_ENGINE + X6_GAME_WHO) ? 1 : 0));
  if (rank < 8) psx_wr8(p, X6_ENGINE + X6_GAME_BOSS_LEVEL, xps_u8(p, BOSS_LEVELS + rank), 0);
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
  if (on(MMX6_FIX_ERRORS)) set_boss_level(p);
  xps_original(p, s_stage_start);
}

static void on_select_load(Psx *p) {
  if (on(MMX6_FIX_REPLOIDS)) forget_lost(p);
  xps_original(p, s_select_load);
}

/* --- sair da fase ---------------------------------------------------------------- */

#define PAUSE_READY 0x800331FCu /* fim da rotina que monta a pausa (s0) */
#define PAUSE_EXIT 0x26u        /* o botão Exit Stage aparece */

/* Os textos da pausa são figuras: no arquivo de desenhos do personagem, a
 * terceira tabela dá, por texto, a quantidade de letras e o número da primeira,
 * contado em letras a partir da própria tabela. Letra: 0, código, x, y. */
#define PAUSE_TEXTS 8u    /* deslocamento da tabela, no começo do arquivo */
#define PAUSE_EXIT_TEXT 21u
#define EXIT_LETTERS 27
#define EXIT_KEPT 10 /* as duas frases começam por "You can quit" */

typedef struct ExitText {
  int count;
  uint8_t letter[EXIT_LETTERS - EXIT_KEPT][3]; /* código, x, y */
} ExitText;

/* "You can quit if / already cleared." */
static const ExitText k_exit_cleared = {27, {{0x81, 0xE2, 0xF4}, {0x75, 0xE8, 0xF4}, {0x70, 0x80, 0x00}, {0x84, 0x88, 0x00}, {0x93, 0x8E, 0x00}, {0x74, 0x96, 0x00},
                                             {0x70, 0x9F, 0x00}, {0x73, 0xA9, 0x00}, {0xA3, 0xB2, 0x00}, {0x72, 0xC0, 0x00}, {0x84, 0xC6, 0x00}, {0x74, 0xCC, 0x00},
                                             {0x70, 0xD5, 0x00}, {0x93, 0xDE, 0x00}, {0x74, 0xE6, 0x00}, {0x73, 0xEF, 0x00}, {0x60, 0xF8, 0x00}}};
/* "You can quit / at any time." */
static const ExitText k_exit_always = {20, {{0x70, 0x80, 0x00}, {0x95, 0x89, 0x00}, {0x70, 0x95, 0x00}, {0x86, 0x9E, 0x00}, {0xA3, 0xA6, 0x00},
                                            {0x95, 0xB4, 0x00}, {0x81, 0xBA, 0x00}, {0x85, 0xC0, 0x00}, {0x74, 0xCB, 0x00}, {0x60, 0xD4, 0x00}}};

/* Troca uma frase pela outra, se a que está lá for a esperada. */
static void change_exit_text(Psx *p, const ExitText *from, const ExitText *to) {
  const uint32_t file = xps_u32(p, X6_SHEET_FILE), table = file + xps_u32(p, file + PAUSE_TEXTS), entry = table + PAUSE_EXIT_TEXT * 4u;
  if (xps_u16(p, entry) != from->count) return;
  const uint32_t first = table + (xps_u16(p, entry + 2) + EXIT_KEPT) * 4u;
  for (int i = 0; i < from->count - EXIT_KEPT; i++)
    for (uint32_t k = 0; k < 3; k++)
      if (xps_u8(p, first + (uint32_t)i * 4u + 1 + k) != from->letter[i][k]) return;
  for (int i = 0; i < to->count - EXIT_KEPT; i++)
    for (uint32_t k = 0; k < 3; k++) psx_wr8(p, first + (uint32_t)i * 4u + 1 + k, to->letter[i][k], 0);
  psx_wr16(p, entry, (uint32_t)to->count, 0);
}

/* O original só mostra o botão em fase já vencida. Na introdução não há para
 * onde sair. */
static void on_pause_ready(Psx *p) {
  const uint8_t stage = xps_u8(p, X6_STAGE);
  const bool free_exit = on(MMX6_FIX_EXIT) && stage != X6_STAGE_INTRO && stage != X6_STAGE_SCENE && (stage < X6_STAGE_SELECT || stage > X6_STAGE_REPORT);
  if (free_exit) psx_wr8(p, p->r[16] + PAUSE_EXIT, 1, 0);
  change_exit_text(p, free_exit ? &k_exit_cleared : &k_exit_always, free_exit ? &k_exit_always : &k_exit_cleared);
}
static PsxBlockFn s_pause_ready;
static void on_pause(Psx *p) {
  on_pause_ready(p);
  xps_original(p, s_pause_ready);
}

/* --- espaços de peça ------------------------------------------------------------- */

#define OVERLAY_LOADED 0x80013E8Cu /* a carga da fase acabou de esperar o CD */
#define PART_SLOTS 0x800F0ED4u     /* na escolha de fase: espaços por rank, de UH a D */

/* No relatório da missão. Armas: figura, texto "You got the ..." e cor. A linha
 * da Rekkoha ficou vazia, e o texto 0x0B, que seria dela, só diz "You got the";
 * o texto inteiro existe no fim da mesma lista, num número que esta tela não
 * alcança. Peças: a figura da Speedster e a da Hyper Dash estão trocadas. */
typedef struct ReportEdit {
  uint32_t at;
  uint8_t was, now;
} ReportEdit;
static const ReportEdit k_report[] = {
    {0x800F369Eu, 0x00, 0x01}, /* depois da arma do X, mostra a técnica do Zero */
    {0x800F3709u, 0x00, 0x5D}, {0x800F370Au, 0x00, 0x0B}, {0x800F370Bu, 0x00, 0x03}, /* Rekkoha */
    {0x800F3710u, 0x6A, 0x6C}, /* Speedster */
    {0x800F3728u, 0x6C, 0x6A}, /* Hyper Dash */
};
#define REPORT_EDITS (sizeof(k_report) / sizeof(k_report[0]))
#define REPORT_TEXTS 0x80103010u /* por texto: quantidade de letras e número da primeira */
#define TEXT_REKKOHA_CUT (REPORT_TEXTS + 0x0Bu * 4u)
#define TEXT_REKKOHA (REPORT_TEXTS + 0xBFu * 4u)
#define FN_MESSAGE 0x80021760u /* a0: mensagem; começa a escrever um texto */

static void fix_report(Psx *p) {
  for (size_t i = 0; i < REPORT_EDITS; i++)
    if (xps_u8(p, k_report[i].at) != k_report[i].was) return;
  for (size_t i = 0; i < REPORT_EDITS; i++) psx_wr8(p, k_report[i].at, k_report[i].now, 0);
}

/* A lista de textos chega depois do código da tela. Quando a primeira mensagem
 * começa, ela já está lá, e a da Rekkoha nunca é a primeira. */
static PsxBlockFn s_message;

static void on_message(Psx *p) {
  if (on(MMX6_FIX_ERRORS) && xps_u8(p, X6_STAGE) == X6_STAGE_REPORT && xps_u32(p, TEXT_REKKOHA_CUT) == 0x01200009u &&
      xps_u32(p, TEXT_REKKOHA) == 0x05370011u)
    psx_wr32(p, TEXT_REKKOHA_CUT, xps_u32(p, TEXT_REKKOHA), 0);
  xps_original(p, s_message);
}

static PsxBlockFn s_loaded;

static void on_loaded(Psx *p) {
  static const uint8_t k_slots[8] = {4, 3, 2, 2, 1, 0, 0, 0};
  if (on(MMX6_FIX_PARTS) && xps_u8(p, X6_STAGE) == X6_STAGE_SELECT) {
    bool known = true;
    for (uint32_t i = 0; i < 8; i++) known = known && xps_u8(p, PART_SLOTS + i) == k_slots[i];
    for (uint32_t i = 0; known && i < 8; i++)
      if (!k_slots[i]) psx_wr8(p, PART_SLOTS + i, 1, 0);
  }
  if (on(MMX6_FIX_ERRORS) && xps_u8(p, X6_STAGE) == X6_STAGE_REPORT) fix_report(p);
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

#define BUTTON_UP 0x04u
#define PLAYER_TOUCHING 0x89u /* 4: teto, 8: chão */
#define PLAYER_FORM 0xE7u     /* 1: Falcon, 3: Blade */
#define FORM_FALCON 1u
#define ACTION_FALCON 0x23u /* dash no ar; parte 0: parado, tomando impulso */
#define FALCON_CLIMB 0x30000u

static PsxBlockFn s_player_action;

/* O jogo escolhe o desenho do dash da Falcon pela velocidade vertical, e os
 * desenhos de subir e de descer em diagonal estão no disco, mas essa
 * velocidade é sempre zero. Aqui ela vem do direcional, enquanto a armadura
 * toma impulso. */
static void falcon_dash(Psx *p) {
  if (xps_u8(p, X6_PLAYER + 2) != 0 || xps_u8(p, X6_PLAYER + 5) != ACTION_FALCON || xps_u8(p, X6_PLAYER + PLAYER_FORM) != FORM_FALCON) return;
  if (xps_u8(p, X6_PLAYER + X6_PLAYER_PHASE) == 0) {
    const uint8_t held = xps_u8(p, X6_PLAYER + X6_PLAYER_HELD) & (BUTTON_UP | BUTTON_DOWN);
    psx_wr32(p, X6_PLAYER + PLAYER_SPEED_Y, held == BUTTON_UP ? FALCON_CLIMB : held == BUTTON_DOWN ? 0u - FALCON_CLIMB : 0u, 0);
  } else if ((int32_t)xps_u32(p, X6_PLAYER + PLAYER_SPEED_Y) > 0 && (xps_u8(p, X6_PLAYER + PLAYER_TOUCHING) & 4u)) {
    psx_wr32(p, X6_PLAYER + PLAYER_SPEED_Y, 0, 0);
  }
}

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
  if (on(MMX6_FIX_FALCON) && p->r[16] == X6_PLAYER) falcon_dash(p);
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

/* --- dano e tiros ---------------------------------------------------------------- */

#define FN_HIT 0x800315CCu      /* a0: inimigo; a1: tiro que encostou nele */
#define FN_SHOT_HIT 0x800319ECu /* a0: tiro; a1: -1 rebateu, 0 acertou, 1 matou */
#define SHOT_MARK 0x64u         /* o inimigo não leva de novo o golpe com a marca do último */
#define HIT_KILLS 0x7Fu         /* na tabela do inimigo: dano que não é dano */
#define SHOT_TRAITS 0x800737D0u /* 5 bytes por tiro; o terceiro: some quando acerta */
enum { SHOT_HALF = 0x09, SHOT_FALCON = 0x13, SHOT_BLADE = 0x2B, SHOT_SABER = 0x32, SHOT_BLADE_SABER = 0x38 };

static PsxBlockFn s_hit, s_shot_hit;

/* Roda a rotina com um byte das tabelas do jogo trocado e desfaz a troca. */
static void with_byte(Psx *p, uint32_t fn, PsxBlockFn orig, uint32_t at, uint32_t value) {
  const uint8_t was = xps_u8(p, at);
  psx_wr8(p, at, value, 0);
  xps_call(p, fn, orig, p->r[31]);
  psx_wr8(p, at, was, 0);
}

/* Na Blade, o tiro carregado tira 5 dos inimigos comuns, e o meio carregado,
 * 7; a ponta do sabre carregado tira 3, e o sabre sem carregar, 4. Aqui o
 * carregado tira pelo menos um ponto a mais que o outro. Onde o original já dá
 * mais (chefes), nada muda. Tabela do inimigo: tipo e dano por tiro. */
static void on_hit(Psx *p) {
  const uint8_t shot = xps_u8(p, p->r[5] + 1);
  if (on(MMX6_FIX_FALCON) && shot == SHOT_FALCON) psx_wr8(p, p->r[5] + SHOT_MARK, 1, 0);
  if (on(MMX6_FIX_BLADE) && (shot == SHOT_BLADE || shot == SHOT_BLADE_SABER)) {
    const uint32_t table = xps_u32(p, p->r[4] + 0x58), strong = table + shot * 2u;
    const uint32_t weak = table + (shot == SHOT_BLADE ? SHOT_HALF : SHOT_SABER) * 2u;
    const uint8_t now = xps_u8(p, strong + 1), least = (uint8_t)(xps_u8(p, weak + 1) + 1);
    if (xps_u8(p, strong) == xps_u8(p, weak) && now > 0 && now < least && least < HIT_KILLS) {
      with_byte(p, FN_HIT, s_hit, strong + 1, least);
      return;
    }
  }
  xps_original(p, s_hit);
}

/* No X5 o tiro carregado da Falcon atravessa os inimigos; no X6 ele some no
 * primeiro. Quem rebate tiro continua rebatendo. O jogo troca a marca deste
 * tiro a cada 4 quadros, e ele acertaria o mesmo inimigo várias vezes: em
 * on_hit a marca fica parada, e cada inimigo leva um golpe só. */
static void on_shot_hit(Psx *p) {
  if (on(MMX6_FIX_FALCON) && xps_u8(p, p->r[4] + 1) == SHOT_FALCON && (int32_t)p->r[5] >= 0) with_byte(p, FN_SHOT_HIT, s_shot_hit, SHOT_TRAITS + SHOT_FALCON * 5u + 2u, 0);
  else xps_original(p, s_shot_hit);
}

/* --- falas ----------------------------------------------------------------------- */

#define FN_SOUND 0x80016C48u      /* a0: banco; a1: som; a2: quem o faz, ou 0 */
#define FN_TITLE 0x8001DEB8u      /* começa a tela de título */
#define FN_LOW_HEALTH 0x8003D014u /* a0: jogador; por quadro */
#define PLAYER_QUIET 0x8Du        /* quadros até a próxima fala */
#define FN_INTRO_DRAW 0x8002048Cu /* primeira chamada depois de cada passo da tela do chefe */
#define FROM_INTRO 0x800E9AD4u    /* e onde ela volta */
#define GAME_INTRO 6u             /* estado do jogo: apresentação do chefe */
#define INTRO_NAMED 12u           /* passo: o nome acabou de aparecer */
#define INTRO_NAMED_TIME 0xB4u
#define INTRO_VOICES 0x800E9864u /* som de cada chefe; ficou no disco, sem uso */
enum { BANK_SCREEN = 0, BANK_PLAYER = 3, BANK_TITLE = 5, VOICE_LOW_HEALTH = 0xF };

static PsxBlockFn s_title, s_low_health, s_intro_draw;

/* next: onde o jogo continua. */
static void say(Psx *p, uint32_t bank, uint32_t sound, uint32_t next) {
  const uint32_t back = p->r[31];
  p->r[4] = bank;
  p->r[5] = sound;
  p->r[6] = 0;
  xps_call(p, FN_SOUND, NULL, next);
  p->r[31] = back;
}

/* A versão americana tirou as chamadas e deixou os sons no disco. */
static void on_title(Psx *p) {
  const uint32_t game = p->r[4];
  if (on(MMX6_FIX_TITLE)) say(p, BANK_TITLE, 0, FN_TITLE);
  p->r[4] = game;
  xps_original(p, s_title);
}

static void on_low_health(Psx *p) {
  const uint32_t player = p->r[4], back = p->r[31];
  const uint8_t was = xps_u8(p, player + PLAYER_QUIET);
  if (!on(MMX6_FIX_VOICES) || was) {
    xps_original(p, s_low_health);
    return;
  }
  xps_call(p, FN_LOW_HEALTH, s_low_health, back);
  if (xps_u8(p, player + PLAYER_QUIET)) say(p, BANK_PLAYER, VOICE_LOW_HEALTH, back);
}

static void on_intro_draw(Psx *p) {
  if (on(MMX6_FIX_VOICES) && p->r[31] == FROM_INTRO && xps_u8(p, X6_ENGINE) == GAME_INTRO && xps_u8(p, X6_ENGINE + 1) == INTRO_NAMED &&
      xps_u16(p, X6_ENGINE + 4) == INTRO_NAMED_TIME) {
    const uint8_t boss = xps_u8(p, X6_ENGINE + X6_GAME_CHOSEN);
    if (boss >= 1 && boss <= 8) say(p, BANK_SCREEN, xps_u8(p, INTRO_VOICES + boss - 1u), FN_INTRO_DRAW);
  }
  xps_original(p, s_intro_draw);
}

/* --- escurecimento --------------------------------------------------------------- */

#define FN_FADE 0x8002ACA8u       /* soma ou tira luz das 512 paletas (8192 cores) */
#define FN_FADE_LAYER 0x8002AF6Cu /* a0: 1 ou 2; o mesmo, só nas paletas marcadas */

static PsxBlockFn s_fade, s_fade_layer;

/* Com a tela escurecendo o jogo refaz as contas a cada quadro. Elas tomam mais
 * de metade do tempo do processador, e o jogo cai para 30 quadros por segundo:
 * nos Giga Attacks e nas conversas com o fundo apagado. */
static void on_fade(Psx *p) {
  if (on(MMX6_FIX_FADES)) xps_call_free(p, FN_FADE, s_fade, p->r[31]);
  else xps_original(p, s_fade);
}
static void on_fade_layer(Psx *p) {
  if (on(MMX6_FIX_FADES)) xps_call_free(p, FN_FADE_LAYER, s_fade_layer, p->r[31]);
  else xps_original(p, s_fade_layer);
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
  xps_hook(table, FN_HIT, on_hit, &s_hit);
  xps_hook(table, FN_MESSAGE, on_message, &s_message);
  xps_hook(table, FN_SHOT_HIT, on_shot_hit, &s_shot_hit);
  xps_hook(table, FN_TITLE, on_title, &s_title);
  xps_hook(table, FN_LOW_HEALTH, on_low_health, &s_low_health);
  xps_hook(table, FN_INTRO_DRAW, on_intro_draw, &s_intro_draw);
  xps_hook(table, FN_FADE, on_fade, &s_fade);
  xps_hook(table, FN_FADE_LAYER, on_fade_layer, &s_fade_layer);
}

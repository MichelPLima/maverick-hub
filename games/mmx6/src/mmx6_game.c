/*
 * Mega Man X6 no hub. O console, o laço e a apresentação são de
 * backends/psx; aqui ficam o menu do jogo e o que depende dos endereços dele
 * (docs/context/mmx6-motor.md).
 */
#include "mmx6_game.h"

#include <stdio.h>
#include <string.h>

#include "app/psx_game.h"
#include "mmx6_install.h"
#include "mmx6_nightmare.h"
#include "mmx6_notice.h"
#include "mmx6_pages.h"
#include "mmx6_ram.h"
#include "mmx6_reform.h"
#include "mmx6_rom_toml.h"
#include "xps_wheel.h"

#ifdef MMX6_HAS_GEN
extern const PsxGenCode mmx6_gen_code;
#endif

static const char *const k_off_on[] = {"off", "on", NULL};
static const char *const k_no_yes[] = {"Não", "Sim", NULL};
static const char *const k_mode[] = {"original", "fixed", "reform", NULL};
static const char *const k_mode_labels[] = {"Original", "Corrigido", "Reforma", NULL};
/* na ordem de Mmx6NightmareWhen */
static const char *const k_effects[] = {"armed", "always", "never", NULL};
static const char *const k_effects_labels[] = {"Se tiver a arma", "Sempre", "Nunca", NULL};

static const MenuItem k_menu[] = {
    {MENU_ITEM_HEADER, "Jogo", NULL, NULL, NULL, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Modo de jogo", "mmx6.mode", k_mode, k_mode_labels, 0, 0, NULL,
     "Corrigido: as mesmas fases, sem as injustiças. Reforma: também com fases refeitas."},
    {MENU_ITEM_HEADER, "No modo Reforma", NULL, NULL, NULL, 0, 0, NULL},
    {MENU_ITEM_READ, "O que muda: antes e agora", NULL, NULL, NULL, 0, 0, NULL,
     "Cada fase e cada regra refeita, explicadas uma a uma. Só leitura.", mmx6_reform_pages},
    {MENU_ITEM_CHOICE, "Amazon Area", "mmx6.reform.amazon", k_off_on, k_no_yes, 1, 0, NULL,
     "Uma ilha no fosso largo da caverna e chão no fim da descida às cegas."},
    {MENU_ITEM_CHOICE, "North Pole Area", "mmx6.reform.north", k_off_on, k_no_yes, 1, 0, NULL,
     "Neve no lugar dos espinhos em dois fossos, e três passagens sempre abertas."},
    {MENU_ITEM_CHOICE, "Magma Area", "mmx6.reform.magma", k_off_on, k_no_yes, 1, 0, NULL,
     "Uma luta com o anel em vez de cinco, e o magma sobe à vista."},
    {MENU_ITEM_CHOICE, "Recycle Lab", "mmx6.reform.recycle", k_off_on, k_no_yes, 1, 0, NULL,
     "A prensa faz barulho e a tela treme antes de ela descer."},
    {MENU_ITEM_CHOICE, "Central Museum", "mmx6.reform.museum", k_off_on, k_no_yes, 1, 0, NULL,
     "Os portais levam primeiro às salas onde falta resgatar alguém."},
    {MENU_ITEM_CHOICE, "Inami Temple", "mmx6.reform.inami", k_off_on, k_no_yes, 1, 0, NULL,
     "A chuva não mata, os alvos caem mais cedo e há menos espinhos no teto."},
    {MENU_ITEM_CHOICE, "Laser Institute", "mmx6.reform.laser", k_off_on, k_no_yes, 1, 0, NULL,
     "Área secreta: um piso só para os dois Reploids entre espinhos."},
    {MENU_ITEM_CHOICE, "Secret Lab 2", "mmx6.reform.labs", k_off_on, k_no_yes, 1, 0, NULL,
     "Rota do Zero: agachado, dá para se abrigar da última prensa."},
    {MENU_ITEM_CHOICE, "Resgate justo", "mmx6.reform.rescue", k_off_on, k_no_yes, 1, 0, NULL,
     "O vírus demora a agarrar o Reploid, e vencer um infectado o traz de volta."},
    {MENU_ITEM_CHOICE, "Nightmare com escolha", "mmx6.reform.nightmare", k_off_on, k_no_yes, 1, 0, NULL,
     "Aviso de cada efeito, almas em dobro sob ele e um escuro menos escuro."},
    {MENU_ITEM_CHOICE, "O Nightmare aparece", "mmx6.reform.effects", k_effects, k_effects_labels, 0, 0, NULL,
     "Com a opção de cima ligada. A arma é a da fase que causa o efeito."},
    {MENU_ITEM_CHOICE, "Chefes", "mmx6.reform.bosses", k_off_on, k_no_yes, 1, 0, NULL,
     "High Max sente o tiro carregado; seis chefes com a vida acertada."},
    {MENU_ITEM_CHOICE, "Ranks PA e UH mais perto", "mmx6.reform.ranks", k_off_on, k_no_yes, 1, 0, NULL,
     "2000 e 4000 almas em vez de 5000 e 9999."},
    {MENU_ITEM_HEADER, "Nos modos Corrigido e Reforma", NULL, NULL, NULL, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Reploids voltam", "mmx6.fix.reploids", k_off_on, k_no_yes, 1, 0, NULL,
     "Quem morreu ou foi infectado está lá de novo quando a fase recomeça."},
    {MENU_ITEM_CHOICE, "Sair de qualquer fase", "mmx6.fix.exit", k_off_on, k_no_yes, 1, 0, NULL,
     "\"Exit Stage\" na pausa mesmo sem ter vencido a fase."},
    {MENU_ITEM_CHOICE, "Vidas a cada fase", "mmx6.fix.lives", k_off_on, k_no_yes, 1, 0, NULL,
     "Toda fase começa com pelo menos 2 vidas, ou 4 com o EX Tank."},
    {MENU_ITEM_CHOICE, "Uma peça desde o rank D", "mmx6.fix.parts", k_off_on, k_no_yes, 1, 0, NULL,
     "No original, as peças resgatadas só servem do rank A em diante."},
    {MENU_ITEM_CHOICE, "Passagem nos laboratórios", "mmx6.fix.maps", k_off_on, k_no_yes, 1, 0, NULL,
     "Laboratórios do Gate: dá para passar com o X sem peça nem armadura."},
    {MENU_ITEM_CHOICE, "Agachado sob a prensa", "mmx6.fix.press", k_off_on, k_no_yes, 1, 0, NULL,
     "Soltar o baixo não levanta o personagem enquanto ele não couber em pé."},
    {MENU_ITEM_CHOICE, "Sentsuizan cancelável", "mmx6.fix.dive", k_off_on, k_no_yes, 1, 0, NULL,
     "Zero: soltar o ataque interrompe o mergulho, que no original vai até o fim."},
    {MENU_ITEM_CHOICE, "Guard Shell sem dano repetido", "mmx6.fix.shield", k_off_on, k_no_yes, 0, 0, NULL,
     "Tira um erro que ajuda: com o escudo encostado, o sabre acerta a cada quadro."},
    {MENU_ITEM_CHOICE, "Blade: carregado mais forte", "mmx6.fix.blade", k_off_on, k_no_yes, 1, 0, NULL,
     "No original, o tiro e o sabre carregados tiram menos que os outros."},
    {MENU_ITEM_CHOICE, "Falcon: tiro e dash do X5", "mmx6.fix.falcon", k_off_on, k_no_yes, 1, 0, NULL,
     "O tiro carregado atravessa, e cima ou baixo leva o dash na diagonal."},
    {MENU_ITEM_CHOICE, "Erros pequenos", "mmx6.fix.errors", k_off_on, k_no_yes, 1, 0, NULL,
     "Rekkoha e figuras das peças no relatório; nível do High Max e do Illumina."},
    {MENU_ITEM_CHOICE, "Falas cortadas", "mmx6.fix.voices", k_off_on, k_no_yes, 1, 0, NULL,
     "O nome de cada chefe e a queixa de vida baixa: estão no disco, sem uso."},
    {MENU_ITEM_CHOICE, "Fala do título", "mmx6.fix.title", k_off_on, k_no_yes, 0, 0, NULL,
     "A voz japonesa na tela de título, que diz \"Rockman X6\"."},
    {MENU_ITEM_CHOICE, "Giga Attack sem lentidão", "mmx6.fix.fades", k_off_on, k_no_yes, 1, 0, NULL,
     "No original o jogo cai para 30 quadros por segundo enquanto a tela escurece."},
    {MENU_ITEM_HEADER, "Melhorias", NULL, NULL, NULL, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Widescreen", "mmx6.widescreen", k_off_on, k_no_yes, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "120 fps", "video.interpolation", k_off_on, k_no_yes, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Carregamento rápido", "mmx6.fast_load", k_off_on, k_no_yes, 0, 0, NULL,
     "As telas de \"Now Loading\" passam bem mais depressa."},
    {MENU_ITEM_CHOICE, "Roda de armas", "mmx6.weapon_wheel", k_off_on, k_no_yes, 0, 0, NULL,
     "Analógico direito: troca de arma e usa sub-tanque sem pausar."},
};

/* --- opções ------------------------------------------------------------------- */

static void set_mode(const Options *o) {
  uint32_t mask = 0;
  char key[32];
  for (int i = 0; i < MMX6_FIX_COUNT; i++) {
    snprintf(key, sizeof(key), "mmx6.fix.%s", mmx6_fix_names[i]);
    if (options_get_bool(o, key, (MMX6_FIX_DEFAULT >> i & 1u) != 0)) mask |= 1u << i;
  }
  const char *mode = options_get(o, "mmx6.mode", "original");
  const bool reform = strcmp(mode, "reform") == 0;
  mmx6_fix_set(reform || strcmp(mode, "fixed") == 0 ? mask : 0);
  uint32_t parts = 0;
  for (int i = 0; i < MMX6_REFORM_COUNT; i++) {
    snprintf(key, sizeof(key), "mmx6.reform.%s", mmx6_reform_names[i]);
    if (options_get_bool(o, key, true)) parts |= 1u << i;
  }
  mmx6_reform_set(reform ? parts : 0);
  mmx6_nightmare_set_when((Mmx6NightmareWhen)options_get_choice(o, "mmx6.reform.effects", k_effects, MMX6_NIGHTMARE_ARMED));
}

static void set_hud(const Options *o) {
  xps_view_set_hud_edge(strcmp(options_get(o, "mmx6.widescreen.hud", "edge"), "center") != 0);
}

static void init(Psx *p, const Options *o) {
  xps_view_after_load(p, NULL);
  xps_view_set_bars(options_get_bool(o, "mmx6.widescreen.bars", true));
  set_hud(o);
  set_mode(o);
  xps_wheel_reset();
  xps_wheel_set_enabled(options_get_bool(o, "mmx6.weapon_wheel", false));
}

/* De volta ao hub: a próxima partida começa do zero. */
static void leave(void) {
  xps_wide_set(0);
  xps_wheel_set_enabled(false);
}

static void after_load(Psx *p, const uint8_t *side) {
  xps_view_after_load(p, side);
  xps_wheel_reset();
}

static void apply_option(const Options *o, const char *key) {
  if (strcmp(key, "mmx6.mode") == 0 || strncmp(key, "mmx6.fix.", 9) == 0 || strncmp(key, "mmx6.reform.", 12) == 0) set_mode(o);
  if (strcmp(key, "mmx6.widescreen.bars") == 0) xps_view_set_bars(options_get_bool(o, key, true));
  if (strcmp(key, "mmx6.widescreen.hud") == 0) set_hud(o);
  if (strcmp(key, "mmx6.weapon_wheel") == 0) xps_wheel_set_enabled(options_get_bool(o, key, false));
}

static void set_view(Psx *p, int margin, bool mid, bool marks) {
  xps_view_set(p, margin, mid, marks);
  xps_wide_set(margin);
}

static bool place(const Psx *p, char *text, size_t n) {
  /* [fase][trecho]; as que faltam são telas e cenas */
  static const char *const k_stages[][2] = {
      {"Eurasia Ruins", NULL},
      {"Amazon Area", NULL},
      {"North Pole Area", NULL},
      {"Magma Area", NULL},
      {"Recycle Lab", "Recycle Lab"},
      {"Central Museum", NULL},
      {"Inami Temple", NULL},
      {"Laser Institute", NULL},
      {"Weapon Center", NULL},
      {NULL, NULL},
      {NULL, NULL},
      {NULL, NULL},
      {"Secret Lab 3", "Secret Lab 3"},
      {NULL, NULL},
      {NULL, NULL},
      {NULL, NULL},
      {"Secret Lab 1", NULL},
      {"Secret Lab 2", NULL},
      {"Secret Lab 2", NULL},
      {"Amazon Area", "North Pole Area"},
      {"Magma Area", "Recycle Lab"},
      {"Central Museum", "Inami Temple"},
      {"Laser Institute", "Weapon Center"}};
  uint32_t stage = xps_u8(p, X6_STAGE), area = xps_u8(p, X6_AREA), state = xps_u8(p, X6_ENGINE);
  if (state < 7 || state > X6_PLAYING || stage >= sizeof(k_stages) / sizeof(k_stages[0]) || area > 1) return false;
  if (!k_stages[stage][area]) return false;
  snprintf(text, n, "%s", k_stages[stage][area]);
  return true;
}

/* Por cima do jogo: o aviso do Nightmare e a roda de armas. */
static void draw_over(const Psx *p) {
  mmx6_notice_draw(p);
  xps_wheel_draw(p);
}

static PsxGame s_game = {
    .id = "mmx6",
    .title = "Mega Man X6",
    .install = mmx6_install,
    .init = init,
    .leave = leave,
    .apply_option = apply_option,
    .set_view = set_view,
    .side_save = xps_view_side_save,
    .after_load = after_load,
    .wheel_enabled = xps_wheel_enabled,
    .wheel_update = xps_wheel_update,
    .wheel_select = xps_wheel_select,
    .wheel_draw = draw_over,
    .place = place,
};

static AppResult run(const AppRun *r) {
#ifdef MMX6_HAS_GEN
  s_game.gen_code = &mmx6_gen_code;
#endif
  s_game.side_size = xps_view_side_size();
  return psx_app_run(&s_game, r);
}

const SnesGame g_mmx6_game = {
    .id = "mmx6",
    .title = "Mega Man X6",
    .rom_toml = k_mmx6_rom_toml,
    .menu = k_menu,
    .menu_count = (int)(sizeof(k_menu) / sizeof(k_menu[0])),
    .run = run,
    .check_patch = psx_app_check_patch,
};

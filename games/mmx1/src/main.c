/*
 * Mega Man X (X1) — executável de desktop.
 *
 * Estado atual: roda a ROM original no modo "timed" do snesrecomp (CPU do
 * LakeSnes com temporização real) e troca rotinas por código recompilado à
 * medida que forem registradas. Sem nenhuma rotina registrada, é o jogo
 * original rodando na infraestrutura do projeto.
 *
 * Uso:
 *   mmx1 [--headless] [--record out.mp4] <rom> [--config rom.toml]
 *        [--profile N] [--recomp off|validate|on] [--fibers off|on]
 *
 *   --config   rom.toml usado na conferência (padrão: o do repositório)
 *   --profile  liga o profiler de chamadas JSR/JSL e, ao sair, imprime no
 *              stderr as N rotinas mais chamadas (entrada do build_gen.py)
 *   --recomp   o que fazer com as rotinas geradas em games/mmx1/gen:
 *                off       não usa (padrão): tudo roda na CPU emulada
 *                validate  roda a ROM, mas confere cada rotina gerada contra
 *                          a original a cada chamada; relatório ao sair
 *                on        troca as rotinas originais pelas geradas
 *   --recomp-range a:b
 *              usa só as rotinas de índice a até b-1 da tabela gerada
 *              (depuração: bisseção de uma rotina que falha ou trava)
 *   --recomp-only arquivo
 *              usa só as rotinas listadas no arquivo (um endereço BBAAAA por
 *              linha; '#' começa comentário). Combina com --recomp-range.
 *   --fibers   off (padrão): as rotinas geradas que cedem a vez ao escalonador
 *              de tarefas ficam de fora e o escalonador roda como na ROM.
 *              on: todas as rotinas interceptadas rodam em fibers
 *              (backends/snes/task_fibers) e as que cedem a vez também são
 *              usadas. Só com --recomp on e com código gerado por
 *              build_gen.py --fibers.
 *   --compare N
 *              confere cada quadro contra a ROM original rodada a partir do
 *              mesmo estado (backends/snes/frame_compare) e detalha até N
 *              quadros divergentes. Endereços de WRAM ignorados vêm de
 *              MMX_CMP_IGNORE ("7E0100-7E02FF,7E0B9E"). Com N negativo, para
 *              no primeiro quadro divergente.
 *   --pad arquivo
 *              controle por script lido do arquivo (backends/snes/pad_script.h),
 *              sem limite de passos. Substitui a entrada ao vivo da porta 1.
 *   --load-state [N:]arquivo
 *              começa do estado salvo (save state do LakeSnes) em vez do boot.
 *              N é o quadro em que o estado foi salvo: a contagem do --pad, do
 *              --save-state e do --exit-frame continua dele, então o mesmo
 *              script serve com e sem o estado. Sem N, conta do zero.
 *   --exit-frame N
 *              sai ao fim do quadro N (na mesma contagem do --pad). O
 *              SNESRECOMP_EXIT_FRAME do snesrecomp conta sempre do início do
 *              processo.
 *   --save-state N:arquivo
 *              salva o estado da máquina ao fim do quadro N (pode repetir).
 *              Não vale com --fibers on: as tarefas suspensas em fibers não
 *              entram no save state.
 *   --shot N:arquivo.png
 *              grava a imagem do quadro N (mesma contagem do --pad).
 *   --window-shot N:arquivo.png
 *              grava a janela inteira no quadro N, com filtro e camadas.
 *   --interp-shot N:arquivo.png
 *              grava o quadro intermediário do 120 fps entre N-1 e N.
 *   --perf     a cada 600 quadros, escreve no log o tempo médio da emulação
 *              (snes_frame_run) e do quadro inteiro.
 *   --options arquivo
 *              arquivo de opções do hub (padrão: maverick-hub.cfg na pasta de
 *              dados do usuário). Ver core/options e docs/build.md.
 *   --set chave=valor
 *              muda uma opção só nesta execução (pode repetir).
 *
 * A janela, o vídeo (filtros), o áudio e a entrada são do core do hub
 * (core/host, core/video, core/audio, core/input); o snesrecomp roda sempre
 * em modo headless por baixo, só como hardware simulado.
 *
 * Variáveis de ambiente úteis do snesrecomp (ver docs/runtime.md dele):
 *   SNESRECOMP_SHOT_FRAMES, SNESRECOMP_EXIT_FRAME, SNESRECOMP_PAD_SCRIPT
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL.h> /* SDL2main renomeia main para SDL_main */
#include <snesrecomp/snesrecomp.h>

/* LakeSnes, para os rastros de som (MMX_VOICE_TRACE). */
#include "apu.h"
#include "dsp.h"
#include "ppu.h"
#include "snes.h"
extern Snes *snesrecomp_get_snes(void);

#include "audio/audio.h"
#include "frame_compare.h"
#include "host/host.h"
#include "input/input.h"
#include "input/touch.h"
#include "audio/msu_pcm.h"
#include "launcher/rom_verify.h"
#include "mods/mods.h"
#include "mods/patch.h"
#include "util/fs.h"
#include "mmx1_msu.h"
#include "mmx1_items.h"
#include "mmx1_save.h"
#include "snes_overclock.h"
#include "mmx1_wide.h"
#include "mmx1_diff.h"
#include "mmx1_glow.h"
#include "mmx1_motion.h"
#include "snes_hooks.h"
#include "options/options.h"
#include "pad_script.h"
#include "snes_call.h"
#include "snes_frame.h"
#include "task_fibers.h"
#include "ui/hub.h"
#include "ui/i18n.h"
#include "ui/menu.h"
#include "ui/perf_hud.h"
#include "ui/save_icon.h"
#include "video/video.h"

/* Texto do games/mmx1/config/rom.toml, embutido pelo CMake (k_mmx1_rom_toml). */
#include "mmx1_rom_toml.h"

#ifdef MMX1_HAS_GEN
/* Gerados por tools/recompiler/build_gen.py em games/mmx1/gen/mmx1_gen.c. */
#define MMX1_GEN_TABLE_VERSION 4
typedef struct GenRoutine {
  unsigned addr;
  int is_long;
  int needs_fiber;
  int entry_p; /* bits M/X do P com que o código foi gerado */
} GenRoutine;
typedef struct GenTasks {
  unsigned task_id, task_start;
  const unsigned *yield;
  int yield_count;
  const unsigned *exit;
  int exit_count;
} GenTasks;
extern const int gen_table_version;
extern const GenRoutine gen_routines[];
extern const int gen_routine_count;
extern const GenTasks gen_tasks;
void gen_register_all(void);
#endif

typedef enum RecompMode { RECOMP_OFF, RECOMP_VALIDATE, RECOMP_ON } RecompMode;

static int g_profile_top = 0;
static RecompMode g_recomp_mode = RECOMP_OFF;
static int g_range_begin = 0, g_range_end = -1; /* -1 = até o fim */
static bool g_fibers = false;
static bool g_perf = false; /* --perf */
static unsigned *g_only = NULL; /* --recomp-only: endereços, ordenados */
static int g_only_n = 0;
static bool g_only_set = false; /* --recomp-only dado (lista vazia = nenhuma rotina) */
static int g_compare = 0; /* 0 = desligado */
#define MAX_SAVE_STATES 32
static struct {
  long frame;
  const char *path;
} g_save_states[MAX_SAVE_STATES];
static int g_save_state_n = 0;
static struct {
  long frame;
  const char *path;
} g_shots[MAX_SAVE_STATES];
static int g_shot_n = 0;
static struct {
  long frame;
  const char *path;
} g_window_shots[MAX_SAVE_STATES];
static int g_window_shot_n = 0;
static struct {
  long frame;
  const char *path;
} g_interp_shots[MAX_SAVE_STATES];
static int g_interp_shot_n = 0;
static const char *g_load_state = NULL;
static long g_start_frame = 0; /* quadro do --load-state */
static bool g_widescreen;      /* mmx1.widescreen */
static bool g_interp;          /* video.interpolation (120 fps) */
static Uint64 g_perf_interp, g_perf_swap; /* --perf: quadro do meio e espera na troca de buffers */
static bool g_held_valid; /* 120 fps: há um quadro anterior guardado */
static const char *g_option_at; /* --option-at (ou MMX_OPTION_AT): testes */

/* 120 fps só faz sentido numa tela de 100 Hz ou mais (ou sem vsync). */
static bool interp_display_ok(void) { return host_display_hz() >= 100 || !host_vsync(); }
static int g_wide_fixed = -1;  /* mmx1.widescreen.extra: pixels de cada lado; -1 = pela janela */

/* Pixels a mais de cada lado para preencher a janela (ou o fixo da opção). */
static int wide_extra(bool headless) {
  if (!g_widescreen) return 0;
  if (g_wide_fixed >= 0) return g_wide_fixed;
  if (headless) return 64;
  int fw, fh;
  host_drawable_size(&fw, &fh);
  const VideoSettings *vs = video_settings();
  /* Com "Esticar" a conta é a do pixel quadrado: o widescreen preenche a tela
   * com imagem de verdade em vez de esticar a de 256 (antes dava 0 e ligar o
   * widescreen não mudava nada). */
  if (fh <= 0) return 0;
  float par = vs->aspect == VIDEO_ASPECT_TV ? 8.0f / 7.0f : 1.0f;
  float avail = (float)fw / ((float)fh / 224.0f) / par; /* largura da janela em pixels do jogo */
  int extra = (int)((avail - 256.0f) * 0.5f);
  return extra < 0 ? 0 : extra;
}
static long g_exit_frame = -1;
static unsigned long g_irq_timing_frames, g_slot6_timing_frames, g_nmi_flag_frames,
    g_nmi_count_frames; /* ver mmx1_compare_mask */

static void report_at_exit(void) {
  if (g_profile_top > 0) recomp_timed_profile_dump(g_profile_top);
  if (g_recomp_mode == RECOMP_VALIDATE) recomp_timed_validate_report();
  if (g_recomp_mode == RECOMP_ON && !g_fibers)
    fprintf(stderr, "mmx1: %lu chamadas desviadas para código recompilado\n",
            recomp_timed_intercept_hits());
  if (g_fibers) snes_tasks_report();
  if (g_recomp_mode == RECOMP_ON) snes_call_report();
  if (g_compare) {
    snes_compare_report();
    fprintf(stderr, "mmx1: ignorados por temporização: $0BA0 (cadeia de IRQ) em %lu quadros, "
            "slot 6 em %lu quadros, $0B9D/$A0 (fim do laço do escalonador) em %lu quadros, "
            "$0B9E (NMI na virada do quadro) em %lu quadros\n",
            g_irq_timing_frames, g_slot6_timing_frames, g_nmi_flag_frames, g_nmi_count_frames);
  }
}

static bool parse_recomp_mode(const char *s, RecompMode *mode) {
  if (strcmp(s, "off") == 0) *mode = RECOMP_OFF;
  else if (strcmp(s, "validate") == 0) *mode = RECOMP_VALIDATE;
  else if (strcmp(s, "on") == 0) *mode = RECOMP_ON;
  else return false;
  return true;
}

static int cmp_unsigned(const void *a, const void *b) {
  unsigned x = *(const unsigned *)a, y = *(const unsigned *)b;
  return x < y ? -1 : x > y;
}

static bool load_only_list(const char *path) {
  FILE *f = fopen(path, "r");
  if (!f) {
    fprintf(stderr, "mmx1: não foi possível ler %s\n", path);
    return false;
  }
  char line[256];
  int cap = 0;
  while (fgets(line, sizeof(line), f)) {
    char *hash = strchr(line, '#');
    if (hash) *hash = 0;
    unsigned addr;
    if (sscanf(line, "%x", &addr) != 1) continue;
    if (g_only_n == cap) {
      cap = cap ? cap * 2 : 256;
      unsigned *n = (unsigned *)realloc(g_only, (size_t)cap * sizeof(unsigned));
      if (!n) break;
      g_only = n;
    }
    g_only[g_only_n++] = addr;
  }
  fclose(f);
  g_only_set = true;
  qsort(g_only, (size_t)g_only_n, sizeof(unsigned), cmp_unsigned);
  return true;
}

#ifdef MMX1_HAS_GEN
static bool routine_selected(int i) {
  int end = g_range_end < 0 || g_range_end > gen_routine_count ? gen_routine_count : g_range_end;
  int begin = g_range_begin < 0 ? 0 : g_range_begin;
  if (i < begin || i >= end) return false;
  if (!g_only_set) return true;
  if (g_only_n == 0) return false;
  unsigned key = gen_routines[i].addr;
  return bsearch(&key, g_only, (size_t)g_only_n, sizeof(unsigned), cmp_unsigned) != NULL;
}
#endif

/* Registra as rotinas geradas. Com fibers, a interceptação é do backend de
 * tarefas e precisa vir depois de recomp_timed_recomp_enable (ver main). */
static bool setup_recomp(RecompMode mode) {
  if (mode == RECOMP_OFF) return true;
#ifdef MMX1_HAS_GEN
  if (gen_table_version != MMX1_GEN_TABLE_VERSION) {
    fprintf(stderr, "mmx1: games/mmx1/gen foi gerado por outra versão do build_gen.py;"
                    " gere de novo\n");
    return false;
  }
  gen_register_all();
  if (g_fibers) return true;
  int used = 0, skipped = 0;
  for (int i = 0; i < gen_routine_count; i++) {
    if (!routine_selected(i)) continue;
    if (gen_routines[i].needs_fiber) { /* cede a vez: só com --fibers on */
      skipped++;
      continue;
    }
    if (mode == RECOMP_VALIDATE)
      recomp_timed_add_validate(gen_routines[i].addr, gen_routines[i].is_long != 0);
    else
      recomp_timed_add_intercept(gen_routines[i].addr, gen_routines[i].is_long != 0);
    used++;
  }
  fprintf(stderr, "mmx1: %d rotinas geradas, modo %s: %d usadas, %d precisam de fiber\n",
          gen_routine_count, mode == RECOMP_VALIDATE ? "validate" : "on", used, skipped);
  return true;
#else
  fprintf(stderr,
          "mmx1: este build não tem código gerado (games/mmx1/gen/mmx1_gen.c).\n"
          "  Gere com tools/recompiler/build_gen.py e rode o CMake de novo.\n");
  return false;
#endif
}

static bool setup_fibers(void) {
#ifdef MMX1_HAS_GEN
  SnesTaskConfig cfg;
  memset(&cfg, 0, sizeof(cfg));
  cfg.task_id_addr = gen_tasks.task_id;
  cfg.task_start_pc = gen_tasks.task_start;
  if (gen_tasks.yield_count > SNES_TASKS_MAX_POINTS || gen_tasks.exit_count > SNES_TASKS_MAX_POINTS ||
      !gen_tasks.task_id) {
    fprintf(stderr, "mmx1: [recomp.tasks] incompleto ou grande demais no código gerado\n");
    return false;
  }
  cfg.yield_count = gen_tasks.yield_count;
  for (int i = 0; i < cfg.yield_count; i++) cfg.yield_points[i] = gen_tasks.yield[i];
  cfg.exit_count = gen_tasks.exit_count;
  for (int i = 0; i < cfg.exit_count; i++) cfg.exit_points[i] = gen_tasks.exit[i];
  if (!snes_tasks_enable(&cfg)) return false;
  int used = 0, fiber_only = 0;
  for (int i = 0; i < gen_routine_count; i++) {
    if (!routine_selected(i)) continue;
    snes_tasks_add_intercept(gen_routines[i].addr, gen_routines[i].is_long != 0,
                             (uint8_t)gen_routines[i].entry_p);
    used++;
    fiber_only += gen_routines[i].needs_fiber != 0;
  }
  fprintf(stderr, "mmx1: %d rotinas geradas, modo on com fibers: %d usadas (%d cedem a vez)\n",
          gen_routine_count, used, fiber_only);
  return true;
#else
  return false;
#endif
}

/* Comparador por quadro: o que não importa no fim de um quadro do X1
 * (ver docs/context/mmx1-escalonador.md). */
static void mark_dead_stacks(const uint8_t *wram, uint8_t *ignore) {
  /* Pilha do escalonador e das tarefas: o que fica abaixo do S é lixo de
   * interrupções e chamadas antigas, e depende de quando o NMI caiu. */
  for (int slot = 0; slot < 7; slot++) {
    const uint8_t *t = wram + 0x30 + slot * 0x10;
    uint16_t top = (uint16_t)(t[6] | (t[7] << 8)); /* $36,x: topo */
    uint16_t base = (uint16_t)(top - 0x3F);
    uint16_t live = (uint16_t)(t[4] | (t[5] << 8)); /* $34,x: S salvo */
    uint16_t last_dead = t[0] == 2 && live >= base && live <= top ? live : top;
    if (top >= 0x013F && top <= 0x02BF) snes_compare_mark(ignore, 0x7E0000u + base, 0x7E0000u + last_dead);
  }
  snes_compare_mark(ignore, 0x7E02C0, 0x7E02FF); /* pilha do escalonador */
}

static void mmx1_compare_mask(const uint8_t *rom, const uint8_t *rec, const uint8_t *before,
                              uint8_t *ignore) {
  mark_dead_stacks(rom, ignore);
  mark_dead_stacks(rec, ignore);
  /* $0BA0: a cadeia de IRQ da tela terminou. Uma rotina nativa roda de uma
   * vez e a IRQ só é atendida quando ela volta; se demorar mais que o
   * intervalo entre duas IRQs, uma se perde e o NMI pula os uploads daquele
   * quadro (como um lag). É temporização, não lógica: conta à parte. */
  if (rom[0x0BA0] != rec[0x0BA0]) {
    g_irq_timing_frames++;
    snes_compare_mark(ignore, 0x7E0BA0, 0x7E0BA0);
  }
  /* Fim do laço do escalonador. $0B9D: o NMI grava $FF e o laço zera em
   * $8080CC, depois de passar por todos os slots. $A0: o slot em que o laço
   * está ($60 = slot 6, o descompressor, que fica com a CPU até o NMI). No
   * mesmo quadro lógico e sem tarefa dos slots 0 a 5 rodando, um lado ainda
   * percorrendo os slots e o outro já no fim (ou no slot 6) é temporização:
   * o código nativo chega lá antes. */
  bool loop_flag = rom[0x0B9D] != rec[0x0B9D] && (rom[0x0B9D] | rec[0x0B9D]) == 0xFF &&
                   (rom[0x0B9D] == 0 || rec[0x0B9D] == 0);
  bool loop_slot = rom[0xA0] != rec[0xA0] && (rom[0xA0] == 0x60 || rec[0xA0] == 0x60);
  if (loop_flag || loop_slot) {
    g_nmi_flag_frames++;
    snes_compare_mark(ignore, 0x7E0B9D, 0x7E0B9D);
    snes_compare_mark(ignore, 0x7E00A0, 0x7E00A0);
  }
  /* $0B9E conta NMIs. Cada quadro é comparado a partir do mesmo estado, então
   * uma diferença de 1 quer dizer que o NMI caiu antes da virada do quadro de
   * um lado e depois do outro (o código nativo chega antes a uma escrita em
   * $4200 que dispara o NMI). Se o handler fez algo diferente, aparece nos
   * outros bytes. */
  if ((uint8_t)(rom[0x0B9E] - rec[0x0B9E] + 1) <= 2 && rom[0x0B9E] != rec[0x0B9E]) {
    g_nmi_count_frames++;
    snes_compare_mark(ignore, 0x7E0B9E, 0x7E0B9E);
  }
  /* Estado do slot 6 (descompressor): rodando ou já terminado depende de
   * quanto ele andou até o NMI. */
  if ((rom[0x90] != rec[0x90] && (rom[0x90] == 3 || rec[0x90] == 3)) || rom[0xF4] != rec[0xF4]) {
    g_slot6_timing_frames++;
    snes_compare_mark(ignore, 0x7E0090, 0x7E009F);
    snes_compare_mark(ignore, 0x7E00F4, 0x7E00F4);
  }
  /* Descompressor do slot 6 ($F4 ligado): ele cede a vez conforme o momento
   * do NMI, então o quanto andou por quadro depende da temporização. A saída
   * vai para o banco $7F a partir de $7F0000 e pode passar de $7F8000; o
   * ponteiro de escrita fica em registrador. No banco $7F, um byte só é
   * ignorado se um dos lados ainda não o escreveu neste quadro (igual ao
   * início do quadro): a frente de escrita. Se os dois escreveram valores
   * diferentes, é divergência. */
  if (rom[0xF4] || rec[0xF4] || before[0xF4]) {
    snes_compare_mark(ignore, 0x7E0000, 0x7E0002); /* contadores do laço dele */
    snes_compare_mark(ignore, 0x7E00F5, 0x7E00FB);
    for (uint32_t i = 0x10000; i < 0x20000; i++)
      if (rom[i] != rec[i] && (rom[i] == before[i] || rec[i] == before[i]))
        snes_compare_mark(ignore, 0x7E0000 + i, 0x7E0000 + i);
  }
}

/* A lógica do quadro terminou se nenhuma tarefa dos slots 0 a 5 está rodando
 * (estado 3). O slot 6 é o descompressor, que roda até o NMI. */
static bool mmx1_frame_done(const uint8_t *wram) {
  for (int slot = 0; slot < 6; slot++)
    if (wram[0x30 + slot * 0x10] == 3) return false;
  return true;
}

static void print_usage(void) {
  fprintf(stderr,
          "uso: mmx1 [--headless] [--record out.mp4] <rom> [--config rom.toml]\n"
          "          [--profile N] [--recomp off|validate|on] [--recomp-range a:b]\n"
          "          [--recomp-only arquivo]\n"
          "          [--fibers off|on] [--compare N] [--pad arquivo]\n"
          "          [--load-state [N:]arquivo] [--save-state N:arquivo]\n"
          "          [--exit-frame N] [--shot N:arquivo.png] [--window-shot N:arquivo.png]\n"
          "          [--interp-shot N:arquivo.png] [--perf]\n"
          "          [--options arquivo] [--set chave=valor]\n");
}

/* rom.toml: o do --config, ou o embutido. */
static char g_rom_toml_buf[8192];
static const char *rom_toml_text(const char *config_path) {
  if (!config_path) return k_mmx1_rom_toml;
  FILE *f = fopen(config_path, "rb");
  if (!f) {
    fprintf(stderr, "mmx1: não foi possível abrir %s\n", config_path);
    return NULL;
  }
  size_t n = fread(g_rom_toml_buf, 1, sizeof(g_rom_toml_buf) - 1, f);
  fclose(f);
  g_rom_toml_buf[n] = '\0';
  return g_rom_toml_buf;
}

static bool verify_rom(const char *toml, const char *rom_path) {
  RomSpec spec;
  char err[512];
  if (!toml || !rom_spec_parse(toml, "rom.toml", &spec, err, sizeof(err))) {
    fprintf(stderr, "mmx1: %s\n", err);
    return false;
  }
  RomVerifyResult result;
  RomVerifyStatus status = rom_verify_file(rom_path, &spec, &result);
  if (status == ROM_VERIFY_OK) {
    fprintf(stderr, "mmx1: ROM conferida: %s%s\n", spec.title,
            result.had_copier_header ? " (header de copiador ignorado)" : "");
    return true;
  }
  if (status == ROM_VERIFY_IO_ERROR) {
    fprintf(stderr, "mmx1: não foi possível ler %s\n", rom_path);
  } else {
    fprintf(stderr,
            "mmx1: a ROM não é a esperada (%s).\n"
            "  esperado: %s, sha256 %s\n"
            "  recebido: sha256 %s\n",
            rom_verify_status_name(status), spec.title, spec.sha256, result.sha256);
  }
  return false;
}

/* Opções de vídeo e áudio a partir do arquivo de opções. */
static void apply_video_options(const Options *o) {
  VideoSettings vs;
  memset(&vs, 0, sizeof(vs));
  vs.filter = (VideoFilter)options_get_choice(o, "video.filter", video_filter_names, VIDEO_FILTER_NEAREST);
  vs.aspect = (VideoAspect)options_get_choice(o, "video.aspect", video_aspect_names, VIDEO_ASPECT_SQUARE);
  vs.color = (VideoColor)options_get_choice(o, "video.color", video_color_names, VIDEO_COLOR_ORIGINAL);
  vs.integer_scale = options_get_bool(o, "video.integer_scale", false);
  vs.curvature = options_get_bool(o, "video.crt_curvature", false);
  video_set_settings(&vs);
}

/* SNESRECOMP_SHOT_FRAMES (contado do início do processo, como no snesrecomp). */
static long g_env_shots[32];
static int g_env_shot_n;
static long g_env_exit = -1;
static void parse_env_capture(void) {
  const char *f = getenv("SNESRECOMP_SHOT_FRAMES");
  while (f && *f && g_env_shot_n < 32) {
    char *end;
    long v = strtol(f, &end, 10);
    if (end == f) break;
    g_env_shots[g_env_shot_n++] = v;
    f = *end == ',' ? end + 1 : end;
  }
  const char *e = getenv("SNESRECOMP_EXIT_FRAME");
  if (e) g_env_exit = strtol(e, NULL, 10);
}

/* Menu de opções (Esc/F1). As melhorias que ainda não existem aparecem
 * desabilitadas, com aviso. */
enum {
  ACTION_RESUME = 1,
  ACTION_QUIT,
  ACTION_INSTALL_MOD,
  ACTION_INSTALL_MOD_FOLDER,
  ACTION_OPEN_MODS,
  ACTION_HUB,
  ACTION_SAVE_STATE,
  ACTION_LOAD_STATE,
  ACTION_LOAD_SAVE,
};
static const char *const k_off_on[] = {"off", "on", NULL};
static const char *const k_no_yes[] = {"Não", "Sim", NULL};
static const char *const k_touch_values[] = {"auto", "on", "off", NULL};
static const char *const k_touch_labels[] = {"Automático", "Sempre", "Nunca", NULL};
static const char *const k_filter_labels[] = {"Original", "Nítido", "Scanlines", "CRT", "Suavizado", NULL};
static const char *const k_color_labels[] = {"Original", "TV", "Vivo", NULL};
static const char *const k_aspect_labels[] = {"Pixel quadrado", "TV (4:3)", "Esticar", NULL};
static const char *const k_volume_values[] = {"0", "10", "20", "30", "40", "50", "60", "70", "80", "90", "100", NULL};
static const char *const k_volume_labels[] = {"0%", "10%", "20%", "30%", "40%", "50%", "60%", "70%", "80%", "90%", "100%", NULL};
#define SOON "Em desenvolvimento: ainda não disponível."

/* Mods (core/mods): pacotes MSU-1 e patches de tradução na pasta
 * <dados do usuário>/mods/mmx1. As escolhas do menu são montadas na hora,
 * pelo que estiver instalado. */
#define MAX_MOD_CHOICES 48
#define MOD_LABEL_MAX 28
static ModList g_mods;
static char g_mods_root[1100];
static char g_legacy_msu[1100], g_legacy_prefix[128]; /* pasta msu1/mmx1, de antes dos mods */
static bool g_legacy_has;
static const char *g_music_values[MAX_MOD_CHOICES + 3], *g_music_labels[MAX_MOD_CHOICES + 3];
static const char *g_patch_values[MAX_MOD_CHOICES + 2], *g_patch_labels[MAX_MOD_CHOICES + 2];
static char g_mod_label_buf[2 * MAX_MOD_CHOICES][MOD_LABEL_MAX + 4];
static char g_music_help[160], g_patch_help[160];
static char g_patched_rom[1200]; /* ROM com o patch aplicado, pronta para carregar */

static void mods_refresh(void) {
  mods_scan(g_mods_root, &g_mods);
  int nm = 0, np = 0, nb = 0;
  g_music_values[nm] = "off";
  g_music_labels[nm++] = "Original";
  if (g_legacy_has) {
    g_music_values[nm] = "msu1";
    g_music_labels[nm++] = "Pasta msu1";
  }
  g_patch_values[np] = "off";
  g_patch_labels[np++] = "Original";
  for (int i = 0; i < g_mods.count && nb < 2 * MAX_MOD_CHOICES; i++) {
    const Mod *m = &g_mods.items[i];
    bool music = m->kind == MOD_MUSIC;
    if (music ? nm > MAX_MOD_CHOICES : np > MAX_MOD_CHOICES) continue;
    char *label = g_mod_label_buf[nb++];
    if (strlen(m->name) > MOD_LABEL_MAX) snprintf(label, MOD_LABEL_MAX + 4, "%.*s...", MOD_LABEL_MAX - 3, m->name);
    else snprintf(label, MOD_LABEL_MAX + 4, "%s", m->name);
    if (music) {
      g_music_values[nm] = m->id;
      g_music_labels[nm++] = label;
    } else {
      g_patch_values[np] = m->id;
      g_patch_labels[np++] = label;
    }
  }
  g_music_values[nm] = g_music_labels[nm] = NULL;
  g_patch_values[np] = g_patch_labels[np] = NULL;
  int music_n = nm - 1, patch_n = np - 1;
  if (music_n) snprintf(g_music_help, sizeof(g_music_help), tr("Pacotes MSU-1 instalados: %d."), music_n);
  else snprintf(g_music_help, sizeof(g_music_help), "%s", tr("Nenhum pacote MSU-1. Instale pela engrenagem do jogo no hub."));
  snprintf(g_patch_help, sizeof(g_patch_help), "%s",
           tr(patch_n ? "Patch .ips/.bps na ROM. Vale ao abrir o jogo."
                      : "Nenhuma tradução. Instale pela engrenagem do jogo no hub."));
}

static void mods_setup(const Options *o) {
  const char *pref = host_pref_path();
  char def_root[1100];
  snprintf(def_root, sizeof(def_root), "%smods%cmmx1", pref,
#ifdef _WIN32
           '\\'
#else
           '/'
#endif
  );
  snprintf(g_mods_root, sizeof(g_mods_root), "%s", options_get(o, "mmx1.mods.dir", def_root));
  char def_legacy[1100];
  snprintf(def_legacy, sizeof(def_legacy), "%smsu1/mmx1", pref);
  snprintf(g_legacy_msu, sizeof(g_legacy_msu), "%s", options_get(o, "mmx1.msu1.dir", def_legacy));
  int tracks = 0;
  char track_dir[1100];
  g_legacy_has = mods_find_tracks(g_legacy_msu, track_dir, sizeof(track_dir), g_legacy_prefix,
                                  sizeof(g_legacy_prefix), &tracks);
  if (g_legacy_has) {
    snprintf(g_legacy_msu, sizeof(g_legacy_msu), "%s", track_dir);
    const char *prefix = options_get(o, "mmx1.msu1.prefix", NULL);
    if (prefix) snprintf(g_legacy_prefix, sizeof(g_legacy_prefix), "%s", prefix);
  }
  mods_refresh();
}

/* Música: o pacote escolhido em Mods > Músicas. Sem escolha gravada, vale a
 * opção antiga mmx1.msu1 (pasta msu1/mmx1). */
static void apply_music_mod(const Options *o) {
  const char *v = options_get(o, "mmx1.mods.music", NULL);
  if (!v) v = options_get_bool(o, "mmx1.msu1", false) ? "msu1" : "off";
  const Mod *m = mods_find(&g_mods, MOD_MUSIC, v);
  if (m) {
    msu_pcm_set_location(m->path, m->prefix);
    mmx1_msu_set_enabled(true);
  } else if (strcmp(v, "msu1") == 0 && g_legacy_has) {
    msu_pcm_set_location(g_legacy_msu, g_legacy_prefix);
    mmx1_msu_set_enabled(true);
  } else {
    mmx1_msu_set_enabled(false);
  }
}

/* IPS feito para ROM com header de copiador? Só dá para saber pelo nome. */
static size_t ips_header_skip(const char *name) {
  char low[256];
  size_t i = 0;
  for (; name[i] && i < sizeof(low) - 1; i++) low[i] = (char)tolower((unsigned char)name[i]);
  low[i] = 0;
  if (!strstr(low, "header")) return 0;
  if (strstr(low, "headerless") || strstr(low, "unheader") || strstr(low, "no header") ||
      strstr(low, "no-header") || strstr(low, "sem header") || strstr(low, "sem-header"))
    return 0;
  return 512;
}

/* Tradução escolhida: aplica o patch na ROM (já conferida) e grava o
 * resultado na pasta de dados, em g_patched_rom. 0 = sem patch, 1 = pronto,
 * -1 = erro (mensagem em err). */
static int prepare_patched_rom(const Options *o, const char *rom_path, char *err, size_t err_n) {
  g_patched_rom[0] = 0;
  const char *v = options_get(o, "mmx1.mods.patch", "off");
  if (strcmp(v, "off") == 0) return 0;
  const Mod *m = mods_find(&g_mods, MOD_PATCH, v);
  if (!m) {
    snprintf(err, err_n, tr("Tradução não encontrada: %s."), v);
    return -1;
  }
  size_t rom_n = 0, patch_n = 0, out_n = 0;
  uint8_t *rom = fs_read_all(rom_path, &rom_n, 16u << 20);
  uint8_t *patch = fs_read_all(m->path, &patch_n, 64u << 20);
  uint8_t *out = NULL;
  PatchStatus st = PATCH_BAD_FORMAT;
  if (rom && patch) {
    /* A ROM conferida pode vir com header de copiador: o patch vale para a
     * ROM sem ele. */
    size_t hdr = rom_n % 1024 == 512 ? 512 : 0;
    char base[256];
    fs_basename(m->path, base, sizeof(base));
    st = patch_apply(patch, patch_n, rom + hdr, rom_n - hdr, ips_header_skip(base), &out, &out_n);
  }
  free(rom);
  free(patch);
  if (st != PATCH_OK) {
    snprintf(err, err_n, "%s: %s.", m->name, tr(rom ? patch_status_text(st) : "não foi possível ler a ROM"));
    return -1;
  }
  snprintf(g_patched_rom, sizeof(g_patched_rom), "%smmx1-mod.sfc", host_pref_path());
  bool ok = fs_write_all(g_patched_rom, out, out_n);
  free(out);
  if (!ok) {
    snprintf(err, err_n, "%s", tr("Não foi possível gravar a ROM com o patch."));
    g_patched_rom[0] = 0;
    return -1;
  }
  fprintf(stderr, "mmx1: tradução %s aplicada (%s)\n", m->name, m->id);
  return 1;
}

/* "Jogo - Opções" no idioma atual (refeito quando o idioma muda). */
static char g_options_title[128];
static const char *g_options_game = "Mega Man X";
static const char *options_title(const char *game) {
  g_options_game = game;
  snprintf(g_options_title, sizeof(g_options_title), "%s - %s", game, tr("Opções"));
  return g_options_title;
}

static const MenuItem k_menu_items[] = {
    {MENU_ITEM_HEADER, "Geral", NULL, NULL, NULL, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Idioma", "ui.language", i18n_values, i18n_labels, 0, 0, NULL},
    {MENU_ITEM_HEADER, "Vídeo", NULL, NULL, NULL, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Filtro", "video.filter", video_filter_names, k_filter_labels, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Proporção", "video.aspect", video_aspect_names, k_aspect_labels, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Cores", "video.color", video_color_names, k_color_labels, 0, 0, NULL,
     "TV: meios-tons mais escuros, como numa TV de tubo. Vivo: cores mais fortes."},
    {MENU_ITEM_CHOICE, "Escala inteira", "video.integer_scale", k_off_on, k_no_yes, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Curvatura (CRT)", "video.crt_curvature", k_off_on, k_no_yes, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Mostrar desempenho", "video.perf_hud", k_off_on, k_no_yes, 0, 0, NULL},
#ifndef __ANDROID__ /* no Android é sempre tela cheia */
    {MENU_ITEM_CHOICE, "Tela cheia", "video.fullscreen", k_off_on, k_no_yes, 0, 0, NULL},
#endif
    {MENU_ITEM_HEADER, "Jogo", NULL, NULL, NULL, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Dificuldade", "mmx1.difficulty", mmx1_diff_values, mmx1_diff_labels, MMX1_DIFF_DEFAULT, 0, NULL},
    {MENU_ITEM_HEADER, "Melhorias", NULL, NULL, NULL, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Widescreen", "mmx1.widescreen", k_off_on, k_no_yes, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Itens da fase", "mmx1.widescreen.items", k_off_on, k_no_yes, 1, 0, NULL,
     "Com widescreen: na margem, o que falta pegar na fase."},
    {MENU_ITEM_CHOICE, "120 fps", "video.interpolation", k_off_on, k_no_yes, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Sem lentidão", "mmx1.overclock", k_off_on, k_no_yes, 0, 0, NULL,
     "CPU do console mais rápida: acaba a lentidão das cenas cheias."},
    {MENU_ITEM_CHOICE, "Sprites sem limite", "video.sprite_unlimited", k_off_on, k_no_yes, 0, 0, NULL,
     "Mostra todos os sprites de cada linha: nada some nas cenas cheias."},
    {MENU_ITEM_CHOICE, "Salvamento automático", "mmx1.autosave", k_off_on, k_no_yes, 0, 0, NULL,
     "Grava o progresso ao pegar um item e ao vencer um chefe."},
    /* Remaster visual: efeitos novos por cima da imagem original. */
    {MENU_ITEM_HEADER, "Aprimoramentos visuais", NULL, NULL, NULL, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Brilho dos tiros", "mmx1.visual.glow", mmx1_glow_values, mmx1_glow_labels, 0, 0, NULL,
     "Os tiros do X brilham com a própria cor e deixam rastro."},
    {MENU_ITEM_CHOICE, "Brilho dos inimigos", "mmx1.visual.glow_world", k_off_on, k_no_yes, 0, 0, NULL,
     "Tiros dos inimigos, explosões e itens também brilham."},
    {MENU_ITEM_CHOICE, "Aura da carga", "mmx1.visual.charge_aura", k_off_on, k_no_yes, 0, 0, NULL,
     "Enquanto o tiro carrega, o X brilha em volta na cor da carga."},
    {MENU_ITEM_CHOICE, "Rastro do dash", "mmx1.visual.dash_trail", k_off_on, k_no_yes, 0, 0, NULL,
     "No dash, imagens do X ficam para trás."},
    {MENU_ITEM_CHOICE, "Luz no cenário", "mmx1.visual.scene_light", k_off_on, k_no_yes, 0, 0, NULL,
     "Tiros, carga e explosões iluminam o cenário em volta."},
    {MENU_ITEM_CHOICE, "Cenário que brilha", "mmx1.visual.glow_scenery", k_off_on, k_no_yes, 0, 0, NULL,
     "Lava, fios e luzes do cenário brilham em algumas fases."},
    {MENU_ITEM_CHOICE, "Profundidade", "mmx1.visual.depth", k_off_on, k_no_yes, 0, 0, NULL,
     "O fundo distante fica suave e enevoado, como se estivesse longe."},
    {MENU_ITEM_CHOICE, "Sombra do X", "mmx1.visual.x_shadow", k_off_on, k_no_yes, 0, 0, NULL,
     "Tiros e explosões perto do X projetam a sombra dele no cenário."},
    {MENU_ITEM_HEADER, "Mods", NULL, NULL, NULL, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Músicas", "mmx1.mods.music", g_music_values, g_music_labels, 0, 0, NULL, g_music_help},
    {MENU_ITEM_CHOICE, "Tradução", "mmx1.mods.patch", g_patch_values, g_patch_labels, 0, 0, NULL, g_patch_help},
    {MENU_ITEM_HEADER, "Áudio", NULL, NULL, NULL, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Volume", "audio.volume", k_volume_values, k_volume_labels, 10, 0, NULL},
    {MENU_ITEM_HEADER, "Controle", NULL, NULL, NULL, 0, 0, NULL},
    {MENU_ITEM_CHOICE, "Controle na tela", "input.touch", k_touch_values, k_touch_labels, 0, 0, NULL},
    {MENU_ITEM_HEADER, "", NULL, NULL, NULL, 0, 0, NULL},
    {MENU_ITEM_ACTION, "Voltar ao jogo", NULL, NULL, NULL, 0, ACTION_RESUME, NULL,
     "Fecha o menu e o jogo segue de onde parou."},
    {MENU_ITEM_ACTION, "Salvar estado", NULL, NULL, NULL, 0, ACTION_SAVE_STATE, NULL,
     "Guarda o momento exato do jogo (F5 no teclado)."},
    {MENU_ITEM_ACTION, "Carregar estado", NULL, NULL, NULL, 0, ACTION_LOAD_STATE, NULL,
     "Volta ao momento guardado (F8 no teclado)."},
    {MENU_ITEM_ACTION, "Carregar jogo salvo", NULL, NULL, NULL, 0, ACTION_LOAD_SAVE, NULL,
     "Volta à seleção de fases com o progresso salvo."},
    {MENU_ITEM_ACTION, "Sair do jogo", NULL, NULL, NULL, 0, ACTION_QUIT, NULL},
};

/* Estado da apresentação (só com janela). */
typedef struct Frontend {
  Options *file;     /* o que vai para o arquivo */
  Options *eff;      /* arquivo + --set: o que vale nesta execução */
  const char *path;  /* arquivo de opções */
  bool dirty;
  int shot_counter;
  bool menu_open;
  Menu menu;
} Frontend;

/* Sem lentidão: overclock da CPU emulada (backends/snes/snes_overclock). O
 * laço de espera do X1 ($8080A1: LDA $0B9D; BEQ, até o NMI) anda no tempo
 * normal. MMX_OVERCLOCK=N troca o fator (testes). */
#define MMX1_OVERCLOCK_FACTOR 3
#define MMX1_IDLE_FIRST 0x8080A1
#define MMX1_IDLE_LAST 0x8080A6
static void apply_overclock(const Options *eff) {
  int factor = options_get_bool(eff, "mmx1.overclock", false) ? MMX1_OVERCLOCK_FACTOR : 1;
  const char *env = getenv("MMX_OVERCLOCK");
  if (env && factor > 1) factor = atoi(env);
  snes_overclock_set_idle(MMX1_IDLE_FIRST, MMX1_IDLE_LAST);
  snes_overclock_set(factor);
}

/* Aplica uma opção mudada no menu. */
static void apply_option(Frontend *fe, const char *key) {
  if (strncmp(key, "video.", 6) == 0) apply_video_options(fe->eff);
  if (strcmp(key, "video.fullscreen") == 0) host_set_fullscreen(options_get_bool(fe->eff, key, false));
  if (strcmp(key, "audio.volume") == 0) audio_set_volume(options_get_int(fe->eff, key, 100));
  if (strcmp(key, "input.touch") == 0) touch_init(fe->eff);
  if (strcmp(key, "video.perf_hud") == 0) perf_hud_set_enabled(options_get_bool(fe->eff, key, false));
  if (strcmp(key, "mmx1.mods.music") == 0) apply_music_mod(fe->eff);
  if (strcmp(key, "ui.language") == 0) {
    i18n_set(options_get(fe->eff, key, "auto"));
    mods_refresh();
    options_title(g_options_game);
  }
  if (strcmp(key, "mmx1.difficulty") == 0) mmx1_diff_set(options_get(fe->eff, key, "normal"));
  if (strcmp(key, "mmx1.widescreen.items") == 0) mmx1_items_set_enabled(options_get_bool(fe->eff, key, true));
  if (strcmp(key, "mmx1.overclock") == 0) apply_overclock(fe->eff);
  if (strcmp(key, "mmx1.autosave") == 0) mmx1_save_set_auto(options_get_bool(fe->eff, key, false));
  if (strcmp(key, "mmx1.visual.glow") == 0) mmx1_glow_set(options_get(fe->eff, key, "off"));
  if (strcmp(key, "mmx1.visual.glow_world") == 0) mmx1_glow_set_world(options_get_bool(fe->eff, key, false));
  if (strcmp(key, "mmx1.visual.charge_aura") == 0) mmx1_glow_set_aura(options_get_bool(fe->eff, key, false));
  if (strcmp(key, "mmx1.visual.dash_trail") == 0) mmx1_glow_set_trail(options_get_bool(fe->eff, key, false));
  if (strcmp(key, "mmx1.visual.scene_light") == 0) mmx1_glow_set_light(options_get_bool(fe->eff, key, false));
  if (strcmp(key, "mmx1.visual.glow_scenery") == 0) mmx1_glow_set_scenery(options_get_bool(fe->eff, key, false));
  if (strcmp(key, "mmx1.visual.depth") == 0) mmx1_glow_set_depth(options_get_bool(fe->eff, key, false));
  if (strcmp(key, "mmx1.visual.x_shadow") == 0) mmx1_glow_set_shadow(options_get_bool(fe->eff, key, false));
  if (strcmp(key, "video.sprite_unlimited") == 0) snes_frame_set_sprite_limit(!options_get_bool(fe->eff, key, false));
  if (strcmp(key, "video.interpolation") == 0) {
    g_interp = options_get_bool(fe->eff, key, false);
    snes_frame_set_interp(g_interp);
    mmx1_motion_set(g_interp);
  }
  if (strcmp(key, "mmx1.widescreen") == 0) {
    g_widescreen = options_get_bool(fe->eff, key, false);
    /* Ligado numa janela estreita: alarga a janela para 16:9. */
    if (g_widescreen && wide_extra(false) < 32) {
      int fw, fh;
      host_drawable_size(&fw, &fh);
      host_set_window_size(fh * 16 / 9, fh);
    }
  }
}

static void set_option(Frontend *fe, const char *key, const char *value) {
  options_set(fe->file, key, value);
  options_set(fe->eff, key, value);
  /* Grava na hora: no Android o app costuma ser encerrado pelo sistema, sem
   * passar pelo fim do main. */
  fe->dirty = !fe->path || !options_save(fe->file, fe->path);
}

static void cycle_choice(Frontend *fe, const char *key, const char *const *names, int count, int def) {
  int cur = options_get_choice(fe->eff, key, names, def);
  set_option(fe, key, names[(cur + 1) % count]);
  apply_video_options(fe->eff);
  fprintf(stderr, "mmx1: %s = %s\n", key, options_get(fe->eff, key, ""));
}

/* Save state (um lugar só) na pasta de dados do usuário. Ao lado, um byte
 * com o estado do MSU-1 (mmx1_msu_spc_stale), que não está na máquina. */
static char g_state_dir[1100]; /* pasta do save state; vazio = desligado */
static bool state_paths(char *sav, char *msu, size_t n) {
  if (!g_state_dir[0]) return false;
  snprintf(sav, n, "%smmx1-estado.sav", g_state_dir);
  snprintf(msu, n, "%smmx1-estado.msu", g_state_dir);
  return true;
}

static bool save_state_slot(void) {
  char sav[1200], msu[1200];
  if (!state_paths(sav, msu, sizeof(sav)) || !snesrecomp_save_state(sav)) return false;
  uint8_t stale = mmx1_msu_spc_stale() ? 1 : 0;
  fs_write_all(msu, &stale, 1);
  save_icon_show();
  return true;
}

static bool load_state_slot(void) {
  char sav[1200], msu[1200];
  if (!state_paths(sav, msu, sizeof(sav)) || !fs_exists(sav) || !snesrecomp_load_state(sav)) return false;
  size_t size = 0;
  uint8_t *stale = fs_read_all(msu, &size, 16);
  mmx1_msu_after_load(stale && size >= 1 && stale[0]);
  free(stale);
  mmx1_motion_reset();
  mmx1_wide_after_load();
  g_held_valid = false;
  return true;
}

/* Carregar jogo salvo: reinicia o console com o carregamento armado
 * (mmx1_save): ele vai direto para a seleção de fases com o progresso. */
static bool load_saved_game(void) {
  if (!mmx1_save_load()) return false;
  snesrecomp_reset();
  mmx1_msu_after_load(false);
  mmx1_wide_after_load();
  g_held_valid = false;
  return true;
}

static void take_screenshot(Frontend *fe) {
  char path[1200];
  snprintf(path, sizeof(path), "%smmx1_%04d.png", host_pref_path(), fe->shot_counter++);
  snes_frame_write_png(path);
}

/* MMX_SOUND_TRACE: lista os comandos que o jogo põe na fila de som
 * ($0B72,x comando, $0B73,x parâmetro, escrita em $0BA3; ver mmx1-som.md). */
static void trace_sound_queue(long frame) {
  static int last = -1, last_song = -1;
  const uint8_t *ram = snes_frame_wram();
  if (ram[0xFFFD] != last_song) {
    fprintf(stderr, "som: quadro %ld musica=$%02X\n", frame, ram[0xFFFD]);
    last_song = ram[0xFFFD];
  }
  int wr = ram[0x0BA3] & 0x1E;
  if (last < 0) last = wr;
  while (last != wr) {
    fprintf(stderr, "som: quadro %ld cmd=$%02X param=$%02X\n", frame, ram[0x0B72 + last], ram[0x0B73 + last]);
    last = (last + 2) & 0x1E;
  }
}

/* MMX_SOUND_INJECT="quadro:cmd:param,...": põe comandos na fila de som
 * (experimentos com o driver do SPC). */
static void inject_sound(long frame) {
  const char *spec = getenv("MMX_SOUND_INJECT");
  while (spec && *spec) {
    long f;
    unsigned cmd, param;
    if (sscanf(spec, "%ld:%x:%x", &f, &cmd, &param) != 3) break;
    if (f == frame) {
      uint8_t *ram = snes_frame_wram();
      int x = ram[0x0BA3] & 0x1E;
      ram[0x0B72 + x] = (uint8_t)cmd;
      ram[0x0B73 + x] = (uint8_t)param;
      ram[0x0BA3] = (uint8_t)((x + 2) & 0x1E);
      fprintf(stderr, "som: quadro %ld injetado cmd=$%02X param=$%02X\n", frame, cmd, param);
    }
    spec = strchr(spec, ',');
    if (spec) spec++;
  }
}

/* MMX_SPRITE_LOG=1: avisa os quadros em que alguma linha passou de 32
 * sprites ou 34 tiles (flags de $213E), onde o limite apaga sprites. */
static void sprite_log(long frame) {
  static int on = -1;
  if (on < 0) on = getenv("MMX_SPRITE_LOG") != NULL;
  if (!on) return;
  Ppu *ppu = snesrecomp_get_snes()->ppu;
  if (ppu->rangeOver || ppu->timeOver)
    fprintf(stderr, "sprites: quadro %ld%s%s\n", frame, ppu->rangeOver ? " mais de 32" : "",
            ppu->timeOver ? " mais de 34 tiles" : "");
}

/* MMX_PPU_INFO=quadro: mostra os registradores dos planos de fundo. */
static void ppu_info(long frame) {
  const char *e = getenv("MMX_PPU_INFO");
  if (!e || strtol(e, NULL, 10) != frame) return;
  Ppu *ppu = snesrecomp_get_snes()->ppu;
  fprintf(stderr, "ppu: modo %d\n", ppu->mode);
  for (int i = 0; i < 4; i++) {
    BgLayer *l = &ppu->bgLayer[i];
    fprintf(stderr, "ppu: BG%d mapa $%04X %s%s tiles $%04X scroll %d,%d main %d sub %d\n", i + 1, l->tilemapAdr,
            l->tilemapWider ? "64" : "32", l->tilemapHigher ? "x64" : "x32", l->tileAdr, l->hScroll, l->vScroll,
            ppu->layer[i].mainScreenEnabled, ppu->layer[i].subScreenEnabled);
  }
  fprintf(stderr, "ppu: sprites $%04X/$%04X tamanho %d\n", ppu->objTileAdr1, ppu->objTileAdr2, ppu->objSize);
  fprintf(stderr,
          "ppu: brilho %d%s; cor: %s%s%s, fixa %d,%d,%d, clip %d, sem conta %d, em BG1-4/OBJ/fundo %d%d%d%d%d%d\n",
          ppu->brightness, ppu->forcedBlank ? " (tela apagada)" : "", ppu->subtractColor ? "subtrai" : "soma",
          ppu->halfColor ? " pela metade" : "", ppu->addSubscreen ? " a subtela" : " a cor fixa", ppu->fixedColorR,
          ppu->fixedColorG, ppu->fixedColorB, ppu->clipMode, ppu->preventMathMode, ppu->mathEnabled[0],
          ppu->mathEnabled[1], ppu->mathEnabled[2], ppu->mathEnabled[3], ppu->mathEnabled[4], ppu->mathEnabled[5]);
  fprintf(stderr, "ppu: janelas 1 %d-%d, 2 %d-%d\n", ppu->window1left, ppu->window1right, ppu->window2left,
          ppu->window2right);
  for (int i = 0; i < 6; i++) {
    const WindowLayer *wl = &ppu->windowLayer[i];
    fprintf(stderr, "ppu: janela da camada %d: 1 %d%s, 2 %d%s, lógica %d; main %d sub %d\n", i, wl->window1enabled,
            wl->window1inversed ? " inv" : "", wl->window2enabled, wl->window2inversed ? " inv" : "", wl->maskLogic,
            i < 5 ? ppu->layer[i].mainScreenWindowed : 0, i < 5 ? ppu->layer[i].subScreenWindowed : 0);
  }
  /* MMX_PPU_DUMP=arquivo: VRAM (64 KiB), CGRAM (512), OAM (512) e OAM alto (32), crus. */
  const char *path = getenv("MMX_PPU_DUMP");
  FILE *f = path ? fopen(path, "wb") : NULL;
  if (f) {
    fwrite(ppu->vram, 2, 0x8000, f);
    fwrite(ppu->cgram, 2, 0x100, f);
    fwrite(ppu->oam, 2, 0x100, f);
    fwrite(ppu->highOam, 1, 0x20, f);
    fclose(f);
  }
  /* Com a luz no cenário (ou o cenário que brilha) ligada, também
   * arquivo.maps: largura e altura (16 bits cada), o mapa das camadas e o do
   * índice da CGRAM de cada pixel, da imagem do quadro. */
  const uint8_t *layers = snes_frame_layers(), *colors = snes_frame_colors();
  int w, h;
  if (path && layers && colors && snes_frame_image(&w, &h)) {
    char mp[1100];
    snprintf(mp, sizeof(mp), "%s.maps", path);
    f = fopen(mp, "wb");
    if (f) {
      uint16_t wh[2] = {(uint16_t)w, (uint16_t)h};
      fwrite(wh, 2, 2, f);
      fwrite(layers, 1, (size_t)w * h, f);
      fwrite(colors, 1, (size_t)w * h, f);
      fclose(f);
    }
  }
}

/* MMX_RAM_POKE="quadro:endereço:valor,...": escreve um byte na WRAM depois
 * do quadro (endereço em hexa, 0-1FFFF; valor em hexa). Depuração. */
/* MMX_RAM_HOLD="endereço:valor,...": escreve o byte depois de todo quadro
 * (testes: vida cheia para o trajeto ir mais longe). MMX_RAM_HOLD_UNTIL=N
 * para de escrever depois do quadro N. Depuração. */
static void hold_ram(long frame) {
  const char *until = getenv("MMX_RAM_HOLD_UNTIL");
  if (until && frame > atol(until)) return;
  const char *spec = getenv("MMX_RAM_HOLD");
  while (spec && *spec) {
    unsigned addr, value;
    if (sscanf(spec, "%x:%x", &addr, &value) != 2) break;
    if (addr < 0x20000) snes_frame_wram()[addr] = (uint8_t)value;
    spec = strchr(spec, ',');
    if (spec) spec++;
  }
}

/* MMX_PC_TRACE="BBAAAA,...": escreve no stderr o quadro, o PC e A, X e Y
 * cada vez que a CPU emulada passa por um desses endereços (ganchos de PC;
 * não pega o que roda recompilado). Depuração: achar quem escreve um
 * endereço da RAM. */
static long g_trace_frame;

static bool on_pc_trace(SnesHookCpu *c, void *u) {
  fprintf(stderr, "pc_trace %ld $%06X A=%04X X=%04X Y=%04X\n", g_trace_frame, (unsigned)(uintptr_t)u,
          snes_hook_a(c), snes_hook_x(c), snes_hook_y(c));
  return false;
}

static void pc_trace_init(void) {
  const char *spec = getenv("MMX_PC_TRACE");
  while (spec && *spec) {
    unsigned long addr = strtoul(spec, NULL, 16);
    snes_hooks_add((uint32_t)addr, on_pc_trace, (void *)(uintptr_t)addr);
    spec = strchr(spec, ',');
    if (spec) spec++;
  }
}

/* MMX_OBJ_TRACE=arquivo: registra cada objeto das filas de inimigos ($0E68,
 * 15 x $40) e de itens ($1628, 16 x $30) que surge ou some, com o x na tela
 * (x - $1E4D), e as mudanças de vida do X ($0BCF) e dos inimigos (+$27).
 * Depuração do widescreen e da dificuldade. */
static void trace_objects(long frame) {
  static FILE *f;
  static uint8_t was[32];
  const char *path = getenv("MMX_OBJ_TRACE");
  if (!f) f = fopen(path, "w");
  if (!f) return;
  const uint8_t *r = snes_frame_wram();
  int cam = r[0x1E4D] | (r[0x1E4E] << 8);
  static int last_hp = -1;
  static uint8_t last_ehp[15];
  int hp = r[0x0BCF] & 0x7F;
  if (hp != last_hp) fprintf(f, "%ld vidaX %d %d\n", frame, last_hp, hp);
  last_hp = hp;
  for (int i = 0; i < 15; i++) {
    uint8_t e = r[0x0E68 + i * 0x40 + 0x27] & 0x7F;
    if (r[0x0E68 + i * 0x40] && e != last_ehp[i]) fprintf(f, "%ld vidaI %d %d %d %d\n", frame, i, r[0x0E68 + i * 0x40 + 0x0A], last_ehp[i], e);
    last_ehp[i] = e;
  }
  for (int i = 0; i < 31; i++) {
    unsigned base = i < 15 ? 0x0E68u + (unsigned)i * 0x40u : 0x1628u + (unsigned)(i - 15) * 0x30u;
    uint8_t on = r[base] != 0;
    if (on != was[i]) {
      int x = r[base + 5] | (r[base + 6] << 8);
      fprintf(f, "%ld %s %d %d %d\n", frame, on ? "nasce" : "some", i, x - cam, r[base + 0x0A]);
      was[i] = on;
    }
  }
  fflush(f);
}

static void poke_ram(long frame) {
  const char *spec = getenv("MMX_RAM_POKE");
  while (spec && *spec) {
    long f;
    unsigned addr, value;
    if (sscanf(spec, "%ld:%x:%x", &f, &addr, &value) != 3) break;
    if (f == frame && addr < 0x20000) {
      snes_frame_wram()[addr] = (uint8_t)value;
      fprintf(stderr, "ram: quadro %ld $%05X = $%02X\n", frame, addr, value);
    }
    spec = strchr(spec, ',');
    if (spec) spec++;
  }
}

/* MMX_RAM_DUMP="N:pasta": grava WRAM (128 KiB) e OAM (544 bytes) a cada N
 * quadros em pasta/ram_QUADRO.bin (estudo da RAM do jogo). */
static void dump_ram(long frame) {
  static int every = -1;
  static char dir[512];
  if (every < 0) {
    every = 0;
    const char *e = getenv("MMX_RAM_DUMP");
    if (e && sscanf(e, "%d:%511s", &every, dir) != 2) every = 0;
  }
  if (every <= 0 || frame % every) return;
  Snes *snes = snesrecomp_get_snes();
  char path[600];
  snprintf(path, sizeof(path), "%s/ram_%06ld.bin", dir, frame);
  FILE *f = fopen(path, "wb");
  if (!f) return;
  fwrite(snes->ram, 1, 0x20000, f);
  fwrite(snes->ppu->oam, 2, 0x100, f);
  fwrite(snes->ppu->highOam, 1, 0x20, f);
  fclose(f);
}

/* MMX_VOICE_TRACE: amostra (SRCN) e envelope de cada voz do DSP por quadro. */
static void trace_voices(long frame) {
  Snes *snes = snesrecomp_get_snes();
  fprintf(stderr, "voz: %ld", frame);
  for (int i = 0; i < 8; i++) {
    DspChannel *c = &snes->apu->dsp->channel[i];
    fprintf(stderr, " %02X:%03X:%+04d", c->srcn, c->gain >> 2, c->volumeL);
  }
  fprintf(stderr, "\n");
}

/* Captura da janela inteira, com filtro e camadas (testes sem olhar a tela). */
static void write_window_shot(const char *path, int fw, int fh) {
  uint8_t *buf = (uint8_t *)malloc((size_t)fw * fh * 4);
  if (buf && video_read_screen(buf, fw, fh)) snes_write_png(path, buf, fw, fh);
  free(buf);
}

static void shutdown_frontend(Frontend *fe, bool headless) {
  if (fe->dirty && fe->path && !options_save(fe->file, fe->path))
    fprintf(stderr, "mmx1: não foi possível gravar as opções em %s\n", fe->path);
  audio_shutdown();
  if (!headless) video_shutdown();
  hub_input_shutdown();
  host_shutdown();
  options_free(fe->file);
  options_free(fe->eff);
  fe->file = fe->eff = NULL;
}

/* O projeto se chamava MMX Recomp Hub e guardava as opções em
 * <dados>/mmx-hub/mmx-hub.cfg. Sem arquivo novo, copia o antigo uma vez (no
 * desktop; no Android o pacote mudou e a pasta antiga é de outro app). */
static void migrate_old_options(const char *pref, const char *path) {
  FILE *f = fopen(path, "rb");
  if (f) {
    fclose(f);
    return;
  }
  size_t n = strlen(pref);
  const char *tail = "maverick-hub";
  size_t tn = strlen(tail);
  if (n < tn + 1 || strncmp(pref + n - tn - 1, tail, tn) != 0) return;
  char old[1200];
  snprintf(old, sizeof(old), "%.*smmx-hub%cmmx-hub.cfg", (int)(n - tn - 1), pref, pref[n - 1]);
  FILE *in = fopen(old, "rb");
  if (!in) return;
  FILE *out = fopen(path, "wb");
  if (out) {
    char buf[4096];
    size_t r;
    while ((r = fread(buf, 1, sizeof(buf), in)) > 0) fwrite(buf, 1, r, out);
    fclose(out);
    printf("opções copiadas de %s\n", old);
  }
  fclose(in);
}

/* Jogos do hub. Só o X1 tem módulo por enquanto. */
static HubGame k_hub_games[] = {
    {"mmx1", "Mega Man X", "SNES", 1993, NULL},
    {"mmx2", "Mega Man X2", "SNES", 1994, NULL},
    {"mmx3", "Mega Man X3", "SNES", 1995, NULL},
    {"mmx4", "Mega Man X4", "PS1", 1997, NULL},
    {"mmx5", "Mega Man X5", "PS1", 2000, NULL},
    {"mmx6", "Mega Man X6", "PS1", 2001, NULL},
};
static Hub g_hub;

/* Opções do jogo abertas pela engrenagem do hub, antes de jogar: as mesmas
 * do menu do jogo, trocando "Voltar ao jogo" e "Sair do jogo" por "Voltar". */
#define MENU_ITEM_COUNT (int)(sizeof(k_menu_items) / sizeof(k_menu_items[0]))
static MenuItem k_hub_menu_items[MENU_ITEM_COUNT + 4];
static int hub_menu_items(void) {
  int n = 0;
  for (int i = 0; i < MENU_ITEM_COUNT; i++) {
    if (k_menu_items[i].kind == MENU_ITEM_ACTION) continue;
    k_hub_menu_items[n++] = k_menu_items[i];
    /* Instalar fica logo depois das escolhas de mods. */
    if (k_menu_items[i].key && strcmp(k_menu_items[i].key, "mmx1.mods.patch") == 0) {
      MenuItem install = {MENU_ITEM_ACTION, "Instalar mod", NULL, NULL, NULL, 0, ACTION_INSTALL_MOD, NULL,
#ifdef __ANDROID__
                          "Escolha um .zip (pacote MSU-1 ou tradução), .ips ou .bps."
#else
                          "Arraste a pasta do mod, o .ips ou o .bps para a janela."
#endif
      };
      k_hub_menu_items[n++] = install;
#ifdef __ANDROID__
      MenuItem folder = {MENU_ITEM_ACTION, "Instalar mod de uma pasta", NULL, NULL, NULL, 0,
                         ACTION_INSTALL_MOD_FOLDER, NULL,
                         "Escolha a pasta com os .pcm (MSU-1) ou o patch (.ips/.bps)."};
      k_hub_menu_items[n++] = folder;
#endif
#ifndef __ANDROID__
      MenuItem open = {MENU_ITEM_ACTION, "Abrir pasta de mods", NULL, NULL, NULL, 0, ACTION_OPEN_MODS, NULL,
                       "Cada pasta ali dentro é um mod; .ips e .bps soltos também."};
      k_hub_menu_items[n++] = open;
#endif
    }
  }
  MenuItem back = {MENU_ITEM_ACTION, "Voltar", NULL, NULL, NULL, 0, ACTION_RESUME, NULL};
  k_hub_menu_items[n++] = back;
  return n;
}

/* Menu do jogo: o mesmo, com "Voltar ao hub" antes de "Sair do jogo" quando
 * o jogo veio do hub. Com a recompilação ligada não há volta: a tabela das
 * rotinas e as fibers ficam presas a esta ROM (e uma tradução escolhida
 * depois pediria tudo interpretado). */
static MenuItem k_game_menu_items[MENU_ITEM_COUNT + 1];
static bool g_states_ok; /* save state e salvamento: só com o jogo interpretado (--recomp off) e sem --compare */
static int game_menu_items(bool with_hub) {
  int n = 0;
  for (int i = 0; i < MENU_ITEM_COUNT; i++) {
    int a = k_menu_items[i].kind == MENU_ITEM_ACTION ? k_menu_items[i].action : 0;
    if (!g_states_ok && (a == ACTION_SAVE_STATE || a == ACTION_LOAD_STATE || a == ACTION_LOAD_SAVE)) continue;
    if (with_hub && k_menu_items[i].kind == MENU_ITEM_ACTION && k_menu_items[i].action == ACTION_QUIT) {
      MenuItem hub = {MENU_ITEM_ACTION, "Voltar ao hub", NULL, NULL, NULL, 0, ACTION_HUB, NULL, NULL};
      k_game_menu_items[n++] = hub;
    }
    k_game_menu_items[n++] = k_menu_items[i];
  }
  return n;
}

/* Mod trazido pelo app (Android: o zip já extraído em <dados>/import) ou
 * arrastado para a janela. Instala, relê a lista e já deixa o mod escolhido.
 * O resultado vai para msg. */
static char g_mod_msg[256];
static bool install_mod(Frontend *fe, const char *path) {
  char import_dir[1100];
  snprintf(import_dir, sizeof(import_dir), "%simport", host_pref_path());
  bool move = strncmp(path, import_dir, strlen(import_dir)) == 0;
  char name[256];
  ModInstall r = mods_install(g_mods_root, path, move, name, sizeof(name));
  if (move) fs_remove_tree(import_dir);
  if (r != MOD_INSTALL_OK) {
    snprintf(g_mod_msg, sizeof(g_mod_msg), "%s",
             tr(r == MOD_INSTALL_NOT_MOD ? "Nada de MSU-1 (.pcm) ou patch (.ips/.bps) ali."
                                         : "Não foi possível copiar o mod."));
    return false;
  }
  mods_refresh();
  char what[160] = "";
  for (int i = 0; i < g_mods.count; i++) {
    const Mod *m = &g_mods.items[i];
    size_t len = strlen(name);
    bool mine = strcmp(m->id, name) == 0 || (strncmp(m->id, name, len) == 0 && m->id[len] == '/');
    if (!mine) continue;
    char part[64];
    if (m->kind == MOD_MUSIC) {
      set_option(fe, "mmx1.mods.music", m->id);
      snprintf(part, sizeof(part), tr(m->tracks == 1 ? "1 faixa" : "%d faixas"), m->tracks);
    } else {
      set_option(fe, "mmx1.mods.patch", m->id);
      snprintf(part, sizeof(part), "%s", tr("patch"));
    }
    size_t w = strlen(what);
    snprintf(what + w, sizeof(what) - w, "%s%s", w ? ", " : "", part);
  }
  snprintf(g_mod_msg, sizeof(g_mod_msg), tr("Mod instalado: %s (%s)."), name, what);
  return true;
}

/* Opção mudada no hub: o que o jogo ainda não começou (música, 120 fps) é
 * lido das opções quando ele começa. */
static void apply_option_hub(Frontend *fe, const char *key) {
  if (strcmp(key, "mmx1.mods.music") == 0 || strcmp(key, "video.interpolation") == 0) return;
  apply_option(fe, key);
}

/* Tela inicial. Devolve true com a ROM escolhida em g_hub.rom_path, ou false
 * se o usuário saiu. */
static bool run_hub(Frontend *fe, const char *x1_rom_toml) {
  k_hub_games[0].rom_toml = x1_rom_toml;
  hub_init(&g_hub, k_hub_games, (int)(sizeof(k_hub_games) / sizeof(k_hub_games[0])));
  Menu menu;
  memset(&menu, 0, sizeof(menu));
  menu.items = k_hub_menu_items;
  menu.count = hub_menu_items();
  bool menu_open = false;
  bool hub_test = getenv("MMX_HUB_TEST") != NULL; /* testes: captura e sai */
  if (getenv("MMX_HUB_OPTIONS_TEST")) { /* testes: abre as opções do primeiro jogo (valor: item do cursor) */
    menu.title = options_title("Mega Man X");
    menu_reset(&menu);
    int at = atoi(getenv("MMX_HUB_OPTIONS_TEST"));
    if (at > 0 && at < menu.count) menu.cursor = at;
    if (getenv("MMX_HUB_NOTICE")) menu.notice = getenv("MMX_HUB_NOTICE");
    menu_open = true;
  }
  static int autoplay = -1; /* testes: MMX_HUB_AUTOPLAY=N joga N vezes sem tocar em nada */
  if (autoplay < 0) autoplay = getenv("MMX_HUB_AUTOPLAY") ? atoi(getenv("MMX_HUB_AUTOPLAY")) : 0;
  for (;;) {
    if (autoplay > 0 && hub_check_saved_rom(&g_hub, 0, fe->eff)) {
      char err[256];
      autoplay--;
      if (prepare_patched_rom(fe->eff, g_hub.rom_path, err, sizeof(err)) >= 0) return true;
    }
    touch_set_context(menu_open ? TOUCH_CONTEXT_MENU : TOUCH_CONTEXT_HUB);
    InputAction actions[32];
    int n = host_poll(actions, 32);
    for (int i = 0; i < n; i++) {
      HubEvent ev = HUB_EVENT_NONE;
      if (actions[i] == INPUT_ACTION_QUIT) return false;
      if (menu_open && actions[i] != INPUT_ACTION_FULLSCREEN && actions[i] != INPUT_ACTION_DROP_FILE) {
        MenuResult r = {MENU_EVENT_NONE, NULL, NULL, 0};
        menu.notice = NULL;
        if (actions[i] == INPUT_ACTION_POINTER) {
          float px, py;
          int pw, ph;
          touch_pointer(&px, &py);
          host_drawable_size(&pw, &ph);
          r = menu_pointer(&menu, px, py, fe->eff, pw, ph);
        } else if (actions[i] == INPUT_ACTION_MENU || actions[i] == INPUT_ACTION_OPTIONS ||
                   actions[i] == INPUT_ACTION_PAUSE) {
          r.event = actions[i] == INPUT_ACTION_PAUSE ? MENU_EVENT_NONE : MENU_EVENT_BACK;
        } else {
          r = menu_handle(&menu, actions[i], fe->eff);
        }
        if (r.event == MENU_EVENT_CHANGED) {
          set_option(fe, r.changed_key, r.changed_value);
          apply_option_hub(fe, r.changed_key);
        } else if (r.event == MENU_EVENT_BACK || (r.event == MENU_EVENT_ACTION && r.action == ACTION_RESUME)) {
          menu_open = false;
        } else if (r.event == MENU_EVENT_ACTION && r.action == ACTION_INSTALL_MOD) {
          menu.notice_error = false;
          menu.notice = tr(host_request_file() ? "Escolha o arquivo do mod."
                                               : "Arraste a pasta do mod, o .ips ou o .bps para a janela.");
        } else if (r.event == MENU_EVENT_ACTION && r.action == ACTION_INSTALL_MOD_FOLDER) {
          menu.notice_error = false;
          menu.notice = tr(host_request_folder() ? "Escolha a pasta do mod."
                                                 : "Arraste a pasta do mod, o .ips ou o .bps para a janela.");
        } else if (r.event == MENU_EVENT_ACTION && r.action == ACTION_OPEN_MODS) {
          fs_mkdirs(g_mods_root);
          menu.notice_error = !host_open_folder(g_mods_root);
          menu.notice = menu.notice_error ? tr("Não foi possível abrir a pasta.") : NULL;
        }
        continue;
      }
      if (actions[i] == INPUT_ACTION_FULLSCREEN) {
        host_set_fullscreen(!host_is_fullscreen());
        set_option(fe, "video.fullscreen", host_is_fullscreen() ? "on" : "off");
        continue;
      }
      if (actions[i] == INPUT_ACTION_DROP_FILE && mods_is_candidate(host_dropped_file())) {
        bool ok = install_mod(fe, host_dropped_file());
        if (menu_open) {
          menu.notice = g_mod_msg;
          menu.notice_error = !ok;
        } else {
          snprintf(g_hub.status, sizeof(g_hub.status), "%s", g_mod_msg);
          g_hub.status_error = !ok;
        }
        continue;
      }
      if (actions[i] == INPUT_ACTION_DROP_FILE) ev = hub_drop_file(&g_hub, host_dropped_file());
      else ev = hub_handle(&g_hub, actions[i], fe->eff);
      if (ev == HUB_EVENT_QUIT) return false;
      if (ev == HUB_EVENT_LAUNCH) {
        /* Tradução com problema: fica no hub com o recado. */
        char err[256];
        if (prepare_patched_rom(fe->eff, g_hub.rom_path, err, sizeof(err)) >= 0) return true;
        snprintf(g_hub.status, sizeof(g_hub.status), "%s", err);
        g_hub.status_error = true;
        continue;
      }
      if (ev == HUB_EVENT_OPTIONS) {
        menu.title = options_title(g_hub.games[g_hub.selected].title);
        menu.notice = NULL;
        menu_reset(&menu);
        menu_open = true;
      }
      if (ev == HUB_EVENT_ROM_SET) {
        /* Android: a cópia do seletor ganha nome definitivo. */
        char adopted_name[64];
        snprintf(adopted_name, sizeof(adopted_name), "rom-%s.bin", g_hub.games[g_hub.selected].id);
        const char *kept = host_adopt_file(g_hub.rom_path, adopted_name);
        if (kept != g_hub.rom_path) snprintf(g_hub.rom_path, sizeof(g_hub.rom_path), "%s", kept);
        char key[64];
        snprintf(key, sizeof(key), "rom.%s", g_hub.games[g_hub.selected].id);
        set_option(fe, key, g_hub.rom_path);
      }
    }
    int fw, fh;
    host_drawable_size(&fw, &fh);
    video_begin(fw, fh);
    hub_draw(&g_hub, fe->eff, fw, fh);
    if (menu_open) {
      menu_draw(&menu, fe->eff, fw, fh);
      touch_draw(fw, fh);
    }
    video_end();
    if (hub_test) {
      write_window_shot(getenv("MMX_HUB_TEST"), fw, fh);
      return false;
    }
    host_present();
    host_wait_frame(60.0);
  }
}

/* Começo do jogo com um jogo salvo (salvamento automático ligado): pergunta
 * se carrega o salvamento ou começa do início, por cima do hub. Voltar
 * (B, Esc) começa do início, que não apaga nada. */
enum { START_NEW, START_LOAD, START_QUIT };
static int ask_saved_game(Frontend *fe, bool from_hub) {
  Mmx1SaveSummary sv;
  if (!mmx1_save_summary(&sv)) return START_NEW;
  static char summary[160];
  snprintf(summary, sizeof(summary), tr("%d de 8 chefes, %d corações, %d sub-tanques, %d peças da armadura."),
           sv.bosses, sv.hearts, sv.tanks, sv.armor);
  MenuItem items[2] = {
      {MENU_ITEM_ACTION, "Carregar jogo salvo", NULL, NULL, NULL, 0, ACTION_LOAD_SAVE, NULL, summary},
      {MENU_ITEM_ACTION, "Começar do início", NULL, NULL, NULL, 0, ACTION_RESUME, NULL,
       "Vai para o título. O salvamento só é trocado quando o jogo novo salvar."},
  };
  Menu m;
  memset(&m, 0, sizeof(m));
  m.title = "Jogo salvo encontrado";
  m.items = items;
  m.count = 2;
  menu_reset(&m);
  for (;;) {
    touch_set_context(TOUCH_CONTEXT_MENU);
    InputAction actions[32];
    int n = host_poll(actions, 32);
    for (int i = 0; i < n; i++) {
      if (actions[i] == INPUT_ACTION_QUIT) return START_QUIT;
      if (actions[i] == INPUT_ACTION_FULLSCREEN) {
        host_set_fullscreen(!host_is_fullscreen());
        set_option(fe, "video.fullscreen", host_is_fullscreen() ? "on" : "off");
        continue;
      }
      MenuResult r;
      if (actions[i] == INPUT_ACTION_POINTER) {
        float px, py;
        int pw, ph;
        touch_pointer(&px, &py);
        host_drawable_size(&pw, &ph);
        r = menu_pointer(&m, px, py, fe->eff, pw, ph);
      } else {
        r = menu_handle(&m, actions[i], fe->eff);
      }
      if (r.event == MENU_EVENT_ACTION) return r.action == ACTION_LOAD_SAVE ? START_LOAD : START_NEW;
      if (r.event == MENU_EVENT_BACK) return START_NEW;
    }
    int fw, fh;
    host_drawable_size(&fw, &fh);
    video_begin(fw, fh);
    if (from_hub) hub_draw(&g_hub, fe->eff, fw, fh);
    menu_draw(&m, fe->eff, fw, fh);
    touch_draw(fw, fh);
    video_end();
    if (getenv("MMX_SAVE_ASK_TEST")) { /* testes: captura e escolhe (valor "arquivo.png:load" carrega) */
      char path[1100];
      snprintf(path, sizeof(path), "%s", getenv("MMX_SAVE_ASK_TEST"));
      char *load = strstr(path, ":load");
      if (load) *load = 0;
      write_window_shot(path, fw, fh);
      return load ? START_LOAD : START_NEW;
    }
    host_present();
    host_wait_frame(60.0);
  }
}

int main(int argc, char **argv) {
  host_log_to_system();
  bool record = false;
  for (int i = 1; i < argc; i++)
    if (strcmp(argv[i], "--record") == 0) record = true;
  argc = snesrecomp_parse_args(argc, argv); /* consome --headless e --record */
  bool headless = platform_is_headless();
  /* O snesrecomp não abre janela nem áudio: quem apresenta é o core do hub. */
  if (!headless) platform_set_headless(NULL);

  const char *rom_path = NULL;
  const char *config_path = NULL; /* NULL: o rom.toml embutido */
  const char *options_path = NULL;
  const char *sets[64];
  int set_n = 0;
  for (int i = 1; i < argc; i++) {
    if (strcmp(argv[i], "--options") == 0 && i + 1 < argc) {
      options_path = argv[++i];
    } else if (strcmp(argv[i], "--set") == 0 && i + 1 < argc) {
      if (set_n == 64 || !strchr(argv[i + 1], '=')) {
        print_usage();
        return 2;
      }
      sets[set_n++] = argv[++i];
    } else if (strcmp(argv[i], "--shot") == 0 && i + 1 < argc) {
      const char *v = argv[++i];
      const char *colon = strchr(v, ':');
      if (!colon || colon == v || g_shot_n == MAX_SAVE_STATES) {
        print_usage();
        return 2;
      }
      g_shots[g_shot_n].frame = strtol(v, NULL, 10);
      g_shots[g_shot_n].path = colon + 1;
      g_shot_n++;
    } else if (strcmp(argv[i], "--window-shot") == 0 && i + 1 < argc) {
      const char *v = argv[++i];
      const char *colon = strchr(v, ':');
      if (!colon || colon == v || g_window_shot_n == MAX_SAVE_STATES) {
        print_usage();
        return 2;
      }
      g_window_shots[g_window_shot_n].frame = strtol(v, NULL, 10);
      g_window_shots[g_window_shot_n].path = colon + 1;
      g_window_shot_n++;
    } else if (strcmp(argv[i], "--interp-shot") == 0 && i + 1 < argc) {
      const char *v = argv[++i];
      const char *colon = strchr(v, ':');
      if (!colon || colon == v || g_interp_shot_n == MAX_SAVE_STATES) {
        print_usage();
        return 2;
      }
      g_interp_shots[g_interp_shot_n].frame = strtol(v, NULL, 10);
      g_interp_shots[g_interp_shot_n].path = colon + 1;
      g_interp_shot_n++;
    } else if (strcmp(argv[i], "--config") == 0 && i + 1 < argc) {
      config_path = argv[++i];
    } else if (strcmp(argv[i], "--profile") == 0 && i + 1 < argc) {
      g_profile_top = atoi(argv[++i]);
    } else if (strcmp(argv[i], "--recomp") == 0 && i + 1 < argc) {
      if (!parse_recomp_mode(argv[++i], &g_recomp_mode)) {
        print_usage();
        return 2;
      }
    } else if (strcmp(argv[i], "--recomp-range") == 0 && i + 1 < argc) {
      if (sscanf(argv[++i], "%d:%d", &g_range_begin, &g_range_end) != 2) {
        print_usage();
        return 2;
      }
    } else if (strcmp(argv[i], "--perf") == 0) {
      g_perf = true;
    } else if (strcmp(argv[i], "--option-at") == 0 && i + 1 < argc) {
      g_option_at = argv[++i];
    } else if (strcmp(argv[i], "--fibers") == 0 && i + 1 < argc) {
      const char *v = argv[++i];
      if (strcmp(v, "on") == 0) g_fibers = true;
      else if (strcmp(v, "off") == 0) g_fibers = false;
      else {
        print_usage();
        return 2;
      }
    } else if (strcmp(argv[i], "--recomp-only") == 0 && i + 1 < argc) {
      if (!load_only_list(argv[++i])) return 2;
    } else if (strcmp(argv[i], "--compare") == 0 && i + 1 < argc) {
      g_compare = atoi(argv[++i]);
      if (!g_compare) g_compare = 1;
    } else if (strcmp(argv[i], "--pad") == 0 && i + 1 < argc) {
      if (!snes_pad_script_load(argv[++i])) return 2;
    } else if (strcmp(argv[i], "--load-state") == 0 && i + 1 < argc) {
      const char *v = argv[++i];
      char *end;
      long n = strtol(v, &end, 10);
      if (end != v && *end == ':' && n >= 0) { /* "N:arquivo" (cuidado com "C:\...") */
        g_start_frame = n;
        v = end + 1;
      }
      g_load_state = v;
    } else if (strcmp(argv[i], "--exit-frame") == 0 && i + 1 < argc) {
      g_exit_frame = strtol(argv[++i], NULL, 10);
    } else if (strcmp(argv[i], "--save-state") == 0 && i + 1 < argc) {
      const char *v = argv[++i];
      const char *colon = strchr(v, ':');
      if (!colon || colon == v || g_save_state_n == MAX_SAVE_STATES) {
        print_usage();
        return 2;
      }
      g_save_states[g_save_state_n].frame = strtol(v, NULL, 10);
      g_save_states[g_save_state_n].path = colon + 1;
      g_save_state_n++;
    } else if (argv[i][0] != '-' && !rom_path) {
      rom_path = argv[i];
    } else {
      print_usage();
      return 2;
    }
  }
  if (!rom_path && headless) {
    print_usage();
    return 2;
  }
  if (g_fibers && g_recomp_mode != RECOMP_ON) {
    fprintf(stderr, "mmx1: --fibers on só vale com --recomp on\n");
    return 2;
  }
  if (g_fibers && g_save_state_n) {
    fprintf(stderr, "mmx1: --save-state não vale com --fibers on\n");
    return 2;
  }

  /* Opções: o arquivo (com janela, o padrão fica na pasta de dados do
   * usuário; em headless só se --options for dado, para que os testes não
   * dependam da máquina), depois os --set, que não são gravados. */
  Frontend fe;
  memset(&fe, 0, sizeof(fe));
  fe.menu.title = options_title("Mega Man X");
  fe.menu.items = k_game_menu_items;
  fe.menu.count = game_menu_items(false);
  /* Testes: desenha o menu por cima sem pausar, para o --window-shot. */
  bool menu_test = getenv("MMX_MENU_TEST") != NULL;
  menu_reset(&fe.menu);
  fe.file = options_create();
  fe.eff = options_create();
  if (!fe.file || !fe.eff) return 1;
  char default_options[1200];
  if (!options_path && !headless) {
    const char *pref = host_pref_path();
    if (pref[0]) {
      snprintf(default_options, sizeof(default_options), "%smaverick-hub.cfg", pref);
      migrate_old_options(pref, default_options);
      options_path = default_options;
    }
  }
  fe.path = options_path;
  if (options_path) {
    options_load(fe.file, options_path);
    options_load(fe.eff, options_path);
  }
  for (int i = 0; i < set_n; i++) options_parse_assignment(fe.eff, sets[i]);

  HostConfig hc;
  memset(&hc, 0, sizeof(hc));
  hc.title = "Maverick Hub";
  hc.headless = headless;
  hc.fullscreen = options_get_bool(fe.eff, "video.fullscreen", false);
  hc.vsync = options_get_bool(fe.eff, "video.vsync", true);
  /* Com widescreen, a janela abre em 16:9 na mesma altura. */
  bool wide_default = options_get_bool(fe.eff, "mmx1.widescreen", false);
  hc.window_w = options_get_int(fe.eff, "video.window_width", wide_default ? 224 * 4 * 16 / 9 : 256 * 4);
  hc.window_h = options_get_int(fe.eff, "video.window_height", 224 * 4);
  if (!host_init(&hc) || (!headless && !video_init(host_is_gles()))) return 1;
  if (!headless) {
    apply_video_options(fe.eff);
    audio_init(48000, options_get_int(fe.eff, "audio.latency_ms", 64));
  } else if (getenv("MMX_AUDIO_CAPTURE")) { /* testes: a saída de áudio num WAV */
    audio_init_capture(getenv("MMX_AUDIO_CAPTURE"), 48000);
  }
  audio_set_volume(options_get_int(fe.eff, "audio.volume", 100));
  audio_set_mixer(msu_pcm_mix, NULL);
  hub_input_init(fe.eff);
  touch_init(fe.eff);

  i18n_set(options_get(fe.eff, "ui.language", "auto"));
  options_title("Mega Man X");
  mods_setup(fe.eff);

  /* Sem ROM na linha de comando: a tela inicial do hub escolhe o jogo e a ROM.
   * "Voltar ao hub" volta para cá com o snesrecomp ainda de pé (desligá-lo
   * fecharia o SDL inteiro): o jogo recomeça ao carregar a ROM de novo. */
  bool from_hub = !rom_path;
  bool started = false;
back_to_hub:
  if (from_hub) {
    if (!run_hub(&fe, rom_toml_text(config_path))) {
      if (started) {
        audio_shutdown();
        video_shutdown();
      }
      shutdown_frontend(&fe, headless);
      if (started) snesrecomp_shutdown();
      return 0;
    }
    rom_path = g_hub.rom_path;
  }

  if (!verify_rom(rom_toml_text(config_path), rom_path)) return 1;
  if (!from_hub) { /* pelo hub, o patch já foi aplicado antes de sair dele */
    char err[256];
    if (prepare_patched_rom(fe.eff, rom_path, err, sizeof(err)) < 0) {
      fprintf(stderr, "mmx1: %s\n", err);
      return 1;
    }
  }
  if (g_patched_rom[0]) {
    /* O código recompilado é da ROM original: com patch, tudo interpretado. */
    if (g_recomp_mode != RECOMP_OFF) fprintf(stderr, "mmx1: com tradução, a recompilação fica desligada\n");
    g_recomp_mode = RECOMP_OFF;
    g_fibers = false;
  }

  if (!started && !snesrecomp_init("Mega Man X", 3)) {
    fprintf(stderr, "mmx1: falha ao iniciar o snesrecomp\n");
    return 1;
  }
  if (!snesrecomp_load_rom(g_patched_rom[0] ? g_patched_rom : rom_path)) {
    fprintf(stderr, "mmx1: falha ao carregar a ROM\n");
    snesrecomp_shutdown();
    return 1;
  }

  if (g_load_state && !snesrecomp_load_state(g_load_state)) {
    snesrecomp_shutdown();
    return 1;
  }

  if (!started) {
    if (!setup_recomp(g_recomp_mode)) {
      snesrecomp_shutdown();
      return 1;
    }
    /* O gancho do modo timed serve à interceptação, à validação e ao profiler. */
    recomp_timed_recomp_enable();
    if (g_profile_top > 0) recomp_timed_profile_enable();
    if (g_fibers && !setup_fibers()) {
      snesrecomp_shutdown();
      return 1;
    }
    atexit(report_at_exit);
  }
  g_states_ok = g_recomp_mode == RECOMP_OFF && !g_compare;
  fe.menu.count = game_menu_items(from_hub && !headless && g_recomp_mode == RECOMP_OFF && !g_compare);

  /* Melhorias com ganchos de PC: depois da recompilação e das fibers. */
  char msu_dir[1200];
  snprintf(msu_dir, sizeof(msu_dir), "%smsu1/mmx1", host_pref_path());
  mmx1_msu_init(fe.eff, msu_dir);
  apply_music_mod(fe.eff);
  perf_hud_set_enabled(options_get_bool(fe.eff, "video.perf_hud", false));
  perf_hud_set_display_hz(host_display_hz());
  mmx1_wide_reset();
  mmx1_wide_init();
  mmx1_items_init();
  mmx1_diff_init();
  mmx1_glow_reset();
  mmx1_glow_init();
  mmx1_glow_set(options_get(fe.eff, "mmx1.visual.glow", "off"));
  mmx1_glow_set_world(options_get_bool(fe.eff, "mmx1.visual.glow_world", false));
  mmx1_glow_set_aura(options_get_bool(fe.eff, "mmx1.visual.charge_aura", false));
  mmx1_glow_set_trail(options_get_bool(fe.eff, "mmx1.visual.dash_trail", false));
  mmx1_glow_set_light(options_get_bool(fe.eff, "mmx1.visual.scene_light", false));
  mmx1_glow_set_scenery(options_get_bool(fe.eff, "mmx1.visual.glow_scenery", false));
  mmx1_glow_set_depth(options_get_bool(fe.eff, "mmx1.visual.depth", false));
  mmx1_glow_set_shadow(options_get_bool(fe.eff, "mmx1.visual.x_shadow", false));
  snes_frame_set_sprite_limit(!options_get_bool(fe.eff, "video.sprite_unlimited", false));
  pc_trace_init();
  mmx1_diff_set(options_get(fe.eff, "mmx1.difficulty", "normal"));
  g_widescreen = options_get_bool(fe.eff, "mmx1.widescreen", false);
  g_interp = options_get_bool(fe.eff, "video.interpolation", false);
  snes_frame_set_interp(g_interp || g_interp_shot_n > 0);
  mmx1_motion_init();
  mmx1_motion_set(g_interp || g_interp_shot_n > 0);
  if (getenv("MMX_MOTION_OFF")) mmx1_motion_set(false); /* teste: casamento pelo desenho */
  g_wide_fixed = options_get_int(fe.eff, "mmx1.widescreen.extra", -1);
  mmx1_wide_set_bars(options_get_bool(fe.eff, "mmx1.widescreen.bars", true));
  mmx1_items_set_enabled(options_get_bool(fe.eff, "mmx1.widescreen.items", true));
  if (!g_compare) apply_overclock(fe.eff);
  {
    char save_path[1200];
    snprintf(save_path, sizeof(save_path), "%smmx1-progresso.txt", host_pref_path());
    snprintf(g_state_dir, sizeof(g_state_dir), "%s", host_pref_path());
    /* Testes: MMX_SAVE_PATH e MMX_STATE_DIR (terminada em barra) trocam os
     * lugares; headless, só com elas, para não mexer nos do usuário. */
    if (headless || getenv("MMX_SAVE_PATH"))
      snprintf(save_path, sizeof(save_path), "%s", getenv("MMX_SAVE_PATH") ? getenv("MMX_SAVE_PATH") : "");
    if (headless || getenv("MMX_STATE_DIR"))
      snprintf(g_state_dir, sizeof(g_state_dir), "%s", getenv("MMX_STATE_DIR") ? getenv("MMX_STATE_DIR") : "");
    mmx1_save_init(save_path);
    mmx1_save_set_auto(g_states_ok && options_get_bool(fe.eff, "mmx1.autosave", false));
    /* Testes: MMX_SAVE_LOAD=1 carrega o salvamento de MMX_SAVE_PATH no boot. */
    if (headless && getenv("MMX_SAVE_LOAD")) mmx1_save_load();
  }
  {
    const char *hud = options_get(fe.eff, "mmx1.widescreen.hud", "edge");
    mmx1_wide_set_hud_edge(strcmp(hud, "center") != 0);
  }
  snes_hooks_install();

  /* Testes: MMX_MENU_TEST=N põe o cursor no item N (negativo: a partir do fim). */
  if (menu_test && atoi(getenv("MMX_MENU_TEST"))) {
    int c = atoi(getenv("MMX_MENU_TEST"));
    fe.menu.cursor = c < 0 ? fe.menu.count + c : c;
  }
  if (g_compare && !started) {
    SnesCompareConfig cmp;
    memset(&cmp, 0, sizeof(cmp));
    cmp.ignore = getenv("MMX_CMP_IGNORE");
    cmp.logical_frame_addr = 0x7E0B9B; /* contador de quadros lógicos do escalonador */
    cmp.max_report = g_compare < 0 ? 1 : g_compare;
    cmp.stop_on_diff = g_compare < 0;
    cmp.frame_mask = mmx1_compare_mask;
    cmp.frame_done = mmx1_frame_done;
    if (!snes_compare_init(&cmp)) {
      snesrecomp_shutdown();
      return 1;
    }
  }

  parse_env_capture();
  bool legacy_pad = getenv("SNESRECOMP_PAD_SCRIPT") != NULL;
  bool sound_trace = getenv("MMX_SOUND_TRACE") != NULL;
  bool voice_trace = getenv("MMX_VOICE_TRACE") != NULL;
  bool sound_inject = getenv("MMX_SOUND_INJECT") != NULL;
  bool ram_poke = getenv("MMX_RAM_POKE") != NULL;
  bool ram_hold = getenv("MMX_RAM_HOLD") != NULL;
  bool obj_trace = getenv("MMX_OBJ_TRACE") != NULL;
  started = true;
  long frame = g_start_frame;
  long frames_run = 0; /* desde o início do processo (variáveis do snesrecomp) */
  snes_pad_script_set_frame((int)frame);
  int status = 0;
  bool running = true, to_hub = false, menu_was_open = false;
  g_held_valid = false;
  fe.menu_open = false;
  {
    /* Jogo salvo no começo: só com o salvamento automático ligado e sem nada
     * de teste que dependa do boot (MMX_SAVE_ASK_TEST força a pergunta). */
    bool test_run = g_load_state || menu_test || legacy_pad || snes_pad_script_count() > 0 || g_shot_n ||
                    g_window_shot_n || g_interp_shot_n || g_exit_frame >= 0 || getenv("MMX_STATE_AT");
    bool ask = options_get_bool(fe.eff, "mmx1.autosave", false) && !test_run;
    if (!headless && g_states_ok && (ask || getenv("MMX_SAVE_ASK_TEST")) && mmx1_save_exists()) {
      int choice = ask_saved_game(&fe, from_hub);
      if (choice == START_QUIT) running = false;
      if (choice == START_LOAD) load_saved_game();
    }
  }
  long frames_since_menu = -1; /* log de quadro lento: quadros desde que o menu fechou */
  while (running) {
    Uint64 lt_start = SDL_GetPerformanceCounter();
    touch_set_context(fe.menu_open ? TOUCH_CONTEXT_MENU : TOUCH_CONTEXT_GAME);
    InputAction actions[32];
    int n = host_poll(actions, 32);
    for (int i = 0; i < n; i++) {
      if (fe.menu_open && actions[i] != INPUT_ACTION_QUIT && actions[i] != INPUT_ACTION_FULLSCREEN &&
          actions[i] != INPUT_ACTION_SCREENSHOT) {
        MenuResult r;
        if (actions[i] == INPUT_ACTION_POINTER) {
          float px, py;
          int pw, ph;
          touch_pointer(&px, &py);
          host_drawable_size(&pw, &ph);
          r = menu_pointer(&fe.menu, px, py, fe.eff, pw, ph);
        } else {
          r = menu_handle(&fe.menu, actions[i], fe.eff);
        }
        if (r.event == MENU_EVENT_CHANGED) {
          set_option(&fe, r.changed_key, r.changed_value);
          apply_option(&fe, r.changed_key);
        } else if (r.event == MENU_EVENT_BACK || (r.event == MENU_EVENT_ACTION && r.action == ACTION_RESUME)) {
          fe.menu_open = false;
        } else if (r.event == MENU_EVENT_ACTION && r.action == ACTION_QUIT) {
          running = false;
        } else if (r.event == MENU_EVENT_ACTION && r.action == ACTION_HUB) {
          running = false;
          to_hub = true;
        } else if (r.event == MENU_EVENT_ACTION &&
                   (r.action == ACTION_SAVE_STATE || r.action == ACTION_LOAD_STATE || r.action == ACTION_LOAD_SAVE)) {
          bool ok = r.action == ACTION_SAVE_STATE   ? save_state_slot()
                    : r.action == ACTION_LOAD_STATE ? load_state_slot()
                                                    : load_saved_game();
          if (ok) {
            fe.menu_open = false;
          } else {
            fe.menu.notice_error = true;
            fe.menu.notice = tr(r.action == ACTION_SAVE_STATE   ? "Não deu para salvar o estado."
                                : r.action == ACTION_LOAD_STATE ? "Nenhum estado salvo."
                                                                : "Nenhum jogo salvo.");
          }
        }
        continue;
      }
      switch (actions[i]) {
      case INPUT_ACTION_MENU:
      case INPUT_ACTION_PAUSE:
        if (!headless) {
          fprintf(stderr, "menu: aberto no quadro %ld\n", frame);
          fe.menu_open = true;
          fe.menu.notice = NULL;
          menu_reset(&fe.menu);
        }
        break;
      case INPUT_ACTION_QUIT: running = false; break;
      case INPUT_ACTION_FULLSCREEN:
        host_set_fullscreen(!host_is_fullscreen());
        set_option(&fe, "video.fullscreen", host_is_fullscreen() ? "on" : "off");
        break;
      case INPUT_ACTION_SCREENSHOT: take_screenshot(&fe); break;
      case INPUT_ACTION_SAVE_STATE:
        if (g_states_ok) save_state_slot();
        break;
      case INPUT_ACTION_LOAD_STATE:
        if (g_states_ok) load_state_slot();
        break;
      case INPUT_ACTION_NEXT_FILTER:
        cycle_choice(&fe, "video.filter", video_filter_names, VIDEO_FILTER_COUNT, VIDEO_FILTER_NEAREST);
        break;
      case INPUT_ACTION_NEXT_ASPECT:
        cycle_choice(&fe, "video.aspect", video_aspect_names, VIDEO_ASPECT_COUNT, VIDEO_ASPECT_SQUARE);
        break;
      default: break;
      }
    }
    if (!running) break;
    if (fe.menu_open) { /* jogo parado: só redesenha o último quadro com o menu */
      menu_was_open = true;
      int fw, fh;
      host_drawable_size(&fw, &fh);
      video_begin(fw, fh);
      menu_draw(&fe.menu, fe.eff, fw, fh);
      touch_draw(fw, fh);
      video_end();
      host_present();
      host_wait_frame(SNES_FRAME_RATE);
      {
        double ms = (double)(SDL_GetPerformanceCounter() - lt_start) * 1000.0 / (double)SDL_GetPerformanceFrequency();
        if (ms > 100.0) fprintf(stderr, "lento: menu aberto, volta de %.0f ms\n", ms);
      }
      continue;
    }
    if (menu_was_open) { /* o som parou com o menu: o anel volta no nível certo */
      menu_was_open = false;
      audio_resync();
      frames_since_menu = 0;
      fprintf(stderr, "menu: fechado no quadro %ld\n", frame);
    }

    /* Testes: --option-at "quadro:chave=valor[,...]" (ou MMX_OPTION_AT) muda
     * uma opção como o menu muda, no quadro dado. */
    {
      const char *at = g_option_at ? g_option_at : getenv("MMX_OPTION_AT");
      while (at && *at) {
        long f = strtol(at, NULL, 10);
        const char *colon = strchr(at, ':'), *end = strchr(at, ',');
        if (!colon) break;
        size_t kvn = end ? (size_t)(end - colon - 1) : strlen(colon + 1);
        char kv[128];
        snprintf(kv, sizeof(kv), "%.*s", (int)kvn, colon + 1);
        char *eq = strchr(kv, '=');
        if (f == frame && eq) {
          *eq = 0;
          /* Só nesta execução: não grava no arquivo de opções do usuário. */
          options_set(fe.eff, kv, eq + 1);
          apply_option(&fe, kv);
          fprintf(stderr, "teste: quadro %ld: %s = %s\n", frame, kv, eq + 1);
        }
        at = end ? end + 1 : NULL;
      }
    }
    snes_frame_set_buttons(headless ? 0 : hub_input_snes_buttons());
    if (legacy_pad) recomp_input_update(); /* SNESRECOMP_PAD_SCRIPT do snesrecomp */
    snes_pad_script_apply();
    if (g_compare) snes_compare_before_frame();
    mmx1_wide_set_extra(wide_extra(headless));
    Uint64 perf_t0 = SDL_GetPerformanceCounter();
    snes_frame_run();
    Uint64 perf_t1 = SDL_GetPerformanceCounter();
    {
      /* Widescreen: tarja preta na margem além dos limites da sala, sem cobrir a HUD. */
      int bl, br;
      mmx1_wide_bars(&bl, &br);
      snes_frame_mask_wide(bl, br);
    }
    mmx1_glow_after_frame();
    Uint64 lt_glow = SDL_GetPerformanceCounter();
    if (g_compare && !snes_compare_after_frame()) break;
    frame++;
    frames_run++;
    mmx1_msu_after_frame();
    if (g_states_ok && mmx1_save_after_frame()) save_icon_show();
    /* Testes: MMX_STATE_AT="s:N,l:M,g:K" salva o estado depois do quadro N,
     * carrega depois do M (como F5 e F8) e carrega o jogo salvo depois do K. */
    if (g_states_ok && getenv("MMX_STATE_AT")) {
      const char *at = getenv("MMX_STATE_AT");
      while (at && *at) {
        char op = at[0];
        long f = strtol(at + 2, NULL, 10);
        if (f == frame && op == 's') fprintf(stderr, "teste: quadro %ld: salvar estado %s\n", frame, save_state_slot() ? "ok" : "falhou");
        if (f == frame && op == 'l') fprintf(stderr, "teste: quadro %ld: carregar estado %s\n", frame, load_state_slot() ? "ok" : "falhou");
        if (f == frame && op == 'g') fprintf(stderr, "teste: quadro %ld: carregar jogo salvo %s\n", frame, load_saved_game() ? "ok" : "falhou");
        at = strchr(at, ',');
        if (at) at++;
      }
    }
    if (sound_trace) trace_sound_queue(frame);
    if (voice_trace) trace_voices(frame);
    if (sound_inject) inject_sound(frame);
    if (ram_poke) poke_ram(frame);
    if (ram_hold) hold_ram(frame);
    if (obj_trace) trace_objects(frame);
    g_trace_frame = frame + 1;
    ppu_info(frame);
    sprite_log(frame);
    dump_ram(frame);
    for (int i = 0; i < g_save_state_n; i++)
      if (g_save_states[i].frame == frame && !snesrecomp_save_state(g_save_states[i].path)) {
        status = 1;
        running = false;
      }
    for (int i = 0; i < g_shot_n; i++)
      if (g_shots[i].frame == frame) snes_frame_write_png(g_shots[i].path);
    for (int i = 0; i < g_env_shot_n; i++)
      if (g_env_shots[i] == frames_run) {
        char path[64];
        snprintf(path, sizeof(path), "screenshot_%04d.png", i);
        snes_frame_write_png(path);
      }
    if (record) snes_frame_present_to_platform();

    {
      int aframes;
      const int16_t *samples = snes_frame_audio(&aframes);
      audio_push(samples, aframes, SNES_DSP_RATE);
    }
    for (int i = 0; i < g_interp_shot_n; i++)
      if (g_interp_shots[i].frame == frame) {
        int w, h;
        const uint32_t *img = snes_frame_interp(0.5f, &w, &h);
        if (img) snes_write_png(g_interp_shots[i].path, img, w, h);
      }
    Uint64 lt_present = SDL_GetPerformanceCounter();
    if (!headless) {
      /* Ritmo: numa tela múltipla de 60 Hz com vsync (k atualizações por
       * quadro), cada quadro vai k vezes e a troca de buffers dá o ritmo; nas
       * outras, o relógio.
       *
       * 120 fps: a sequência na tela é ..., quadro F-1, meio entre F-1 e F,
       * quadro F, ... Mostrar o quadro F-1 (guardado) logo depois de emular F
       * e só então desenhar o do meio deixa um trabalho só entre duas trocas
       * (emular ou desenhar o do meio); fazer os dois em seguida passava de
       * uma atualização de 120 Hz no celular. Custa meio quadro de atraso. */
      int k = host_vsync_multiple(SNES_FRAME_RATE);
      bool twice = g_interp && (k >= 2 || (k == 0 && interp_display_ok()));
      int presents = k >= 1 ? k : (twice ? 2 : 1);
      static uint32_t *held; /* quadro anterior, para o 120 fps */
      static int held_w, held_h, held_cap;
      if (!twice) g_held_valid = false;
      for (int pi = 0; pi < presents; pi++) {
        bool second_half = pi >= presents / 2;
        bool first_of_image = pi == 0 || (twice && pi == presents / 2);
        if (first_of_image) {
          int w = 0, h = 0;
          const uint32_t *img = NULL;
          Mmx1GlowImage glow_img = MMX1_GLOW_CURRENT;
          if (!twice) {
            img = snes_frame_image(&w, &h);
          } else if (!second_half) {
            /* Primeira metade: o quadro anterior (ou este, no primeiro). */
            if (g_held_valid) {
              img = held;
              w = held_w;
              h = held_h;
              glow_img = MMX1_GLOW_PREVIOUS;
            } else {
              img = snes_frame_image(&w, &h);
            }
          } else {
            Uint64 it0 = SDL_GetPerformanceCounter();
            img = g_held_valid ? snes_frame_interp(0.5f, &w, &h) : NULL;
            g_perf_interp += SDL_GetPerformanceCounter() - it0;
            if (img) glow_img = MMX1_GLOW_MIDDLE;
            else img = snes_frame_image(&w, &h); /* sem par: já o quadro novo */
          }
          img = mmx1_glow_image(glow_img, img, w, h);
          video_upload_game(img, w, h, w);
          mmx1_glow_present(glow_img, w, h);
        }
        int fw, fh;
        host_drawable_size(&fw, &fh);
        video_begin(fw, fh);
        if (menu_test) menu_draw(&fe.menu, fe.eff, fw, fh);
        save_icon_draw();
        touch_draw(fw, fh);
        perf_hud_draw(fw, fh);
        video_end();
        if (pi == presents - 1)
          for (int i = 0; i < g_window_shot_n; i++)
            if (g_window_shots[i].frame == frame) write_window_shot(g_window_shots[i].path, fw, fh);
        Uint64 pt0 = SDL_GetPerformanceCounter();
        host_present();
        g_perf_swap += SDL_GetPerformanceCounter() - pt0;
        perf_hud_present(first_of_image);
        host_wait_frame(SNES_FRAME_RATE * presents);
      }
      if (twice) {
        /* Guarda este quadro para a primeira metade do próximo. */
        int w, h;
        const uint32_t *img = snes_frame_image(&w, &h);
        if (w * h > held_cap) {
          uint32_t *nb = (uint32_t *)realloc(held, (size_t)w * h * sizeof(uint32_t));
          if (nb) {
            held = nb;
            held_cap = w * h;
          }
        }
        if (held && w * h <= held_cap) {
          memcpy(held, img, (size_t)w * h * sizeof(uint32_t));
          held_w = w;
          held_h = h;
          g_held_valid = true;
        }
      }
    }
    perf_hud_frame((double)(perf_t1 - perf_t0) * 1000.0 / (double)SDL_GetPerformanceFrequency());
    {
      /* Quadro lento (mais de 100 ms): onde foi o tempo, para o log do sistema. */
      Uint64 lt_end = SDL_GetPerformanceCounter();
      double f = 1000.0 / (double)SDL_GetPerformanceFrequency();
      if ((double)(lt_end - lt_start) * f > 100.0)
        fprintf(stderr,
                "lento: quadro %ld: %.0f ms (entrada %.0f, emulação %.0f, brilho %.0f, depois %.0f, tela %.0f), quadros desde o menu %ld\n",
                frame, (double)(lt_end - lt_start) * f, (double)(perf_t0 - lt_start) * f,
                (double)(perf_t1 - perf_t0) * f, (double)(lt_glow - perf_t1) * f, (double)(lt_present - lt_glow) * f,
                (double)(lt_end - lt_present) * f, frames_since_menu);
      /* Nos 10 s depois de fechar o menu: tempo de cada 60 quadros. */
      static Uint64 since_t;
      if (frames_since_menu == 0) since_t = lt_start;
      if (frames_since_menu >= 0 && frames_since_menu < 600 && frames_since_menu % 60 == 59) {
        fprintf(stderr, "depois do menu: quadros %ld a %ld em %.0f ms\n", frames_since_menu - 59, frames_since_menu,
                (double)(lt_end - since_t) * f);
        since_t = lt_end;
      }
      if (frames_since_menu >= 0 && ++frames_since_menu > 3600) frames_since_menu = -1;
    }
    if (g_perf) {
      static Uint64 emu_sum, frame_sum, last;
      static int count;
      Uint64 now = SDL_GetPerformanceCounter();
      emu_sum += perf_t1 - perf_t0;
      if (last) frame_sum += now - last;
      last = now;
      if (++count == 600) {
        double f = 1000.0 / (double)SDL_GetPerformanceFrequency();
        fprintf(stderr,
                "perf: quadro %ld: emulação %.2f ms, quadro do meio %.2f ms, espera na troca %.2f ms, quadro %.2f "
                "ms (média de 600)\n",
                frame, (double)emu_sum * f / 600.0, (double)g_perf_interp * f / 600.0,
                (double)g_perf_swap * f / 600.0, (double)frame_sum * f / 599.0);
        emu_sum = frame_sum = 0;
        g_perf_interp = g_perf_swap = 0;
        last = 0;
        count = 0;
      }
    }
    if (frame == g_exit_frame || frames_run == g_env_exit) break;
    if (getenv("MMX_TO_HUB_AT") && frame == atol(getenv("MMX_TO_HUB_AT"))) { /* testes */
      to_hub = true;
      break;
    }
  }

  if (fe.dirty && fe.path && !options_save(fe.file, fe.path))
    fprintf(stderr, "mmx1: não foi possível gravar as opções em %s\n", fe.path);
  if (to_hub) {
    msu_pcm_stop();
    mmx1_wide_set_extra(0);
    snes_frame_set_wide(0);
    rom_path = NULL;
    g_patched_rom[0] = 0;
    goto back_to_hub;
  }
  audio_shutdown();
  if (!headless) video_shutdown();
  shutdown_frontend(&fe, headless);
  snesrecomp_shutdown();
  return status;
}

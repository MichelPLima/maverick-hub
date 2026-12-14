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
 *
 * Variáveis de ambiente úteis do snesrecomp (ver docs/runtime.md dele):
 *   SNESRECOMP_SHOT_FRAMES, SNESRECOMP_EXIT_FRAME, SNESRECOMP_PAD_SCRIPT
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL.h> /* SDL2main renomeia main para SDL_main */
#include <snesrecomp/snesrecomp.h>

#include "launcher/rom_verify.h"
#include "frame_compare.h"
#include "pad_script.h"
#include "snes_call.h"
#include "task_fibers.h"

#ifndef MMX1_DEFAULT_ROM_TOML
#define MMX1_DEFAULT_ROM_TOML "games/mmx1/config/rom.toml"
#endif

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
static const char *g_load_state = NULL;
static long g_start_frame = 0; /* quadro do --load-state */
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
          "          [--exit-frame N]\n");
}

static bool verify_rom(const char *config_path, const char *rom_path) {
  RomSpec spec;
  char err[512];
  if (!rom_spec_load(config_path, &spec, err, sizeof(err))) {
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

int main(int argc, char **argv) {
  argc = snesrecomp_parse_args(argc, argv); /* consome --headless e --record */

  const char *rom_path = NULL;
  const char *config_path = MMX1_DEFAULT_ROM_TOML;
  for (int i = 1; i < argc; i++) {
    if (strcmp(argv[i], "--config") == 0 && i + 1 < argc) {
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
  if (!rom_path) {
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

  if (!verify_rom(config_path, rom_path)) return 1;

  if (!snesrecomp_init("Mega Man X", 3)) {
    fprintf(stderr, "mmx1: falha ao iniciar o snesrecomp\n");
    return 1;
  }
  if (!snesrecomp_load_rom(rom_path)) {
    fprintf(stderr, "mmx1: falha ao carregar a ROM\n");
    snesrecomp_shutdown();
    return 1;
  }

  if (g_load_state && !snesrecomp_load_state(g_load_state)) {
    snesrecomp_shutdown();
    return 1;
  }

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
  atexit(report_at_exit); /* SNESRECOMP_EXIT_FRAME sai via exit() */

  if (g_compare) {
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

  long frame = g_start_frame;
  snes_pad_script_set_frame((int)frame);
  while (snesrecomp_realframe_begin()) {
    snes_pad_script_apply();
    if (g_compare) snes_compare_before_frame();
    snesrecomp_realframe_end();
    if (g_compare && !snes_compare_after_frame()) break;
    frame++;
    for (int i = 0; i < g_save_state_n; i++)
      if (g_save_states[i].frame == frame && !snesrecomp_save_state(g_save_states[i].path)) {
        snesrecomp_shutdown();
        return 1;
      }
    if (frame == g_exit_frame) break;
  }

  snesrecomp_shutdown();
  return 0;
}

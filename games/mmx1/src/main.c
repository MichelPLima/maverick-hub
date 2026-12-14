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
 *        [--profile N] [--recomp off|validate|on]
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

#ifndef MMX1_DEFAULT_ROM_TOML
#define MMX1_DEFAULT_ROM_TOML "games/mmx1/config/rom.toml"
#endif

#ifdef MMX1_HAS_GEN
/* Gerados por tools/recompiler/build_gen.py em games/mmx1/gen/mmx1_gen.c. */
typedef struct GenRoutine {
  unsigned addr;
  int is_long;
} GenRoutine;
extern const GenRoutine gen_routines[];
extern const int gen_routine_count;
void gen_register_all(void);
#endif

typedef enum RecompMode { RECOMP_OFF, RECOMP_VALIDATE, RECOMP_ON } RecompMode;

static int g_profile_top = 0;
static RecompMode g_recomp_mode = RECOMP_OFF;
static int g_range_begin = 0, g_range_end = -1; /* -1 = até o fim */

static void report_at_exit(void) {
  if (g_profile_top > 0) recomp_timed_profile_dump(g_profile_top);
  if (g_recomp_mode == RECOMP_VALIDATE) recomp_timed_validate_report();
  if (g_recomp_mode == RECOMP_ON)
    fprintf(stderr, "mmx1: %lu chamadas desviadas para código recompilado\n",
            recomp_timed_intercept_hits());
}

static bool parse_recomp_mode(const char *s, RecompMode *mode) {
  if (strcmp(s, "off") == 0) *mode = RECOMP_OFF;
  else if (strcmp(s, "validate") == 0) *mode = RECOMP_VALIDATE;
  else if (strcmp(s, "on") == 0) *mode = RECOMP_ON;
  else return false;
  return true;
}

static bool setup_recomp(RecompMode mode) {
  if (mode == RECOMP_OFF) return true;
#ifdef MMX1_HAS_GEN
  gen_register_all();
  int end = g_range_end < 0 || g_range_end > gen_routine_count ? gen_routine_count : g_range_end;
  int begin = g_range_begin < 0 ? 0 : g_range_begin;
  for (int i = begin; i < end; i++) {
    if (mode == RECOMP_VALIDATE)
      recomp_timed_add_validate(gen_routines[i].addr, gen_routines[i].is_long != 0);
    else
      recomp_timed_add_intercept(gen_routines[i].addr, gen_routines[i].is_long != 0);
  }
  fprintf(stderr, "mmx1: rotinas geradas %d..%d de %d, modo %s\n", begin, end - 1,
          gen_routine_count, mode == RECOMP_VALIDATE ? "validate" : "on");
  return true;
#else
  fprintf(stderr,
          "mmx1: este build não tem código gerado (games/mmx1/gen/mmx1_gen.c).\n"
          "  Gere com tools/recompiler/build_gen.py e rode o CMake de novo.\n");
  return false;
#endif
}

static void print_usage(void) {
  fprintf(stderr,
          "uso: mmx1 [--headless] [--record out.mp4] <rom> [--config rom.toml]\n"
          "          [--profile N] [--recomp off|validate|on] [--recomp-range a:b]\n");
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

  if (!setup_recomp(g_recomp_mode)) {
    snesrecomp_shutdown();
    return 1;
  }

  /* O gancho do modo timed serve à interceptação, à validação e ao profiler. */
  recomp_timed_recomp_enable();
  if (g_profile_top > 0) recomp_timed_profile_enable();
  atexit(report_at_exit); /* SNESRECOMP_EXIT_FRAME sai via exit() */

  while (snesrecomp_realframe_begin()) snesrecomp_realframe_end();

  snesrecomp_shutdown();
  return 0;
}

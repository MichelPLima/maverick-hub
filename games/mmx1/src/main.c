/*
 * Mega Man X (X1) — executável de desktop.
 *
 * Estado atual: roda a ROM original no modo "timed" do snesrecomp (CPU do
 * LakeSnes com temporização real) e troca rotinas por código recompilado à
 * medida que forem registradas. Sem nenhuma rotina registrada, é o jogo
 * original rodando na infraestrutura do projeto.
 *
 * Uso:
 *   mmx1 [--headless] [--record out.mp4] <rom> [--config rom.toml] [--profile N]
 *
 *   --config   rom.toml usado na conferência (padrão: o do repositório)
 *   --profile  liga o profiler de chamadas JSR/JSL e, ao sair, imprime no
 *              stderr as N rotinas mais chamadas (entrada do autogen.py)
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

static int g_profile_top = 0;

static void dump_profile_at_exit(void) {
  if (g_profile_top > 0) recomp_timed_profile_dump(g_profile_top);
}

static void print_usage(void) {
  fprintf(stderr,
          "uso: mmx1 [--headless] [--record out.mp4] <rom> [--config rom.toml] [--profile N]\n");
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

  /* O gancho de interceptação também é o que alimenta o profiler. */
  recomp_timed_recomp_enable();
  if (g_profile_top > 0) {
    recomp_timed_profile_enable();
    atexit(dump_profile_at_exit); /* SNESRECOMP_EXIT_FRAME sai via exit() */
  }

  while (snesrecomp_realframe_begin()) snesrecomp_realframe_end();

  snesrecomp_shutdown();
  return 0;
}

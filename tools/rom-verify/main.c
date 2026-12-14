/*
 * rom-verify: confere uma ROM contra o rom.toml de um jogo.
 *
 *   rom-verify <rom.toml> <arquivo da ROM>   confere e sai com 0 se bater
 *   rom-verify --hash <arquivo>              só imprime o SHA-256 do arquivo
 *
 * Códigos de saída: 0 ok, 1 ROM diferente, 2 erro de uso ou de leitura.
 */

#include <stdio.h>
#include <string.h>

#include "launcher/rom_verify.h"

static void print_usage(void) {
  fprintf(stderr,
          "uso:\n"
          "  rom-verify <rom.toml> <arquivo da ROM>\n"
          "  rom-verify --hash <arquivo>\n");
}

static int hash_only(const char *path) {
  /* Usa uma spec vazia só para reaproveitar a leitura e o corte de header. */
  RomSpec spec;
  memset(&spec, 0, sizeof(spec));
  RomVerifyResult result;
  if (rom_verify_file(path, &spec, &result) == ROM_VERIFY_IO_ERROR) {
    fprintf(stderr, "erro: não foi possível ler %s\n", path);
    return 2;
  }
  printf("%s  %s\n", result.sha256, path);
  printf("tamanho: %zu bytes%s\n", result.file_size,
         result.had_copier_header ? " (com header de copiador; hash calculado sem ele)" : "");
  return 0;
}

int main(int argc, char **argv) {
  if (argc == 3 && strcmp(argv[1], "--hash") == 0) return hash_only(argv[2]);
  if (argc != 3 || argv[1][0] == '-') {
    print_usage();
    return 2;
  }

  RomSpec spec;
  char err[512];
  if (!rom_spec_load(argv[1], &spec, err, sizeof(err))) {
    fprintf(stderr, "erro: %s\n", err);
    return 2;
  }

  RomVerifyResult result;
  RomVerifyStatus status = rom_verify_file(argv[2], &spec, &result);
  if (status == ROM_VERIFY_IO_ERROR) {
    fprintf(stderr, "erro: não foi possível ler %s\n", argv[2]);
    return 2;
  }

  printf("esperado: %s (%zu bytes)\n", spec.title[0] ? spec.title : "(sem título)", spec.size);
  printf("  sha256  %s\n", spec.sha256);
  printf("arquivo:  %s (%zu bytes%s)\n", argv[2], result.file_size,
         result.had_copier_header ? ", header de copiador ignorado" : "");
  printf("  sha256  %s\n", result.sha256);

  if (status == ROM_VERIFY_OK) {
    printf("resultado: ok\n");
    return 0;
  }
  printf("resultado: %s\n", rom_verify_status_name(status));
  return 1;
}

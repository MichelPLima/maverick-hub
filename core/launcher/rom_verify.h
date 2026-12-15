#ifndef MMX_CORE_LAUNCHER_ROM_VERIFY_H
#define MMX_CORE_LAUNCHER_ROM_VERIFY_H

/*
 * Conferência da ROM fornecida pelo usuário contra a ROM base de um jogo.
 *
 * A ROM base é descrita na seção [rom] de games/<jogo>/config/rom.toml.
 * O hash registrado é sempre o da ROM sem header de copiador. Se o arquivo
 * tiver um header de 512 bytes (tamanho % 1024 == 512), ele é ignorado na
 * conferência e o resultado informa isso.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../util/sha256.h"

#define ROM_COPIER_HEADER_SIZE 512

typedef struct RomSpec {
  char title[128];
  char region[16];
  int revision;
  size_t size;                     /* tamanho esperado, sem header */
  char sha256[SHA256_HEX_SIZE];    /* hex minúsculo */
} RomSpec;

typedef enum RomVerifyStatus {
  ROM_VERIFY_OK = 0,
  ROM_VERIFY_HASH_MISMATCH,
  ROM_VERIFY_SIZE_MISMATCH,
  ROM_VERIFY_IO_ERROR,
} RomVerifyStatus;

typedef struct RomVerifyResult {
  RomVerifyStatus status;
  size_t file_size;                /* tamanho do arquivo como veio */
  bool had_copier_header;
  char sha256[SHA256_HEX_SIZE];    /* hash calculado, sem header */
} RomVerifyResult;

/*
 * Lê a seção [rom] de um rom.toml. Aceita só o subconjunto de TOML que o
 * projeto usa: seções, chave = "string" ou chave = inteiro, e comentários #.
 * Retorna false e preenche err em caso de erro.
 */
bool rom_spec_load(const char *path, RomSpec *spec, char *err, size_t err_size);

/* O mesmo, a partir do texto do rom.toml (ex.: embutido no executável).
 * name só aparece nas mensagens de erro. */
bool rom_spec_parse(const char *text, const char *name, RomSpec *spec, char *err, size_t err_size);

/* Confere um buffer já carregado (caminho usado no Android). */
RomVerifyStatus rom_verify_buffer(const uint8_t *data, size_t len, const RomSpec *spec,
                                  RomVerifyResult *result);

/* Lê o arquivo e confere. */
RomVerifyStatus rom_verify_file(const char *path, const RomSpec *spec, RomVerifyResult *result);

const char *rom_verify_status_name(RomVerifyStatus status);

#endif

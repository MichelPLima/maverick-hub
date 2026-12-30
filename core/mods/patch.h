/*
 * Patches de ROM (traduções e hacks): IPS e BPS, aplicados na memória. Os de
 * disco (PPF e xdelta) só são reconhecidos aqui: quem os aplica são mods/ppf.h e
 * mods/vcdiff.h.
 *
 * O BPS traz o CRC32 da ROM de origem, então um patch feito para outra versão
 * é recusado. O IPS não traz nada disso: só dá para conferir o tamanho.
 * Patches IPS feitos para ROM com header de copiador (512 bytes antes da ROM)
 * são aplicados com header_skip = 512.
 */
#ifndef MMX_CORE_MODS_PATCH_H
#define MMX_CORE_MODS_PATCH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum PatchFormat {
  PATCH_FORMAT_NONE,
  PATCH_FORMAT_IPS,
  PATCH_FORMAT_BPS,
  PATCH_FORMAT_PPF,
  PATCH_FORMAT_XDELTA,
} PatchFormat;

typedef enum PatchStatus {
  PATCH_OK,
  PATCH_BAD_FORMAT,   /* não é o formato esperado, ou está corrompido */
  PATCH_WRONG_SOURCE, /* feito para outra ROM (CRC32 do BPS, bloco do PPF, somas do xdelta) */
  PATCH_TOO_BIG,      /* a ROM resultante passaria do limite */
  PATCH_NO_MEMORY,    /* ou sem espaço para gravar */
  PATCH_CANCELLED,
} PatchStatus;

/* Andamento de um patch demorado, de 0 a 1. false: desistir. */
typedef bool (*PatchProgress)(void *user, float done);

/* Formato pelo começo do arquivo ("PATCH", "BPS1", "PPF10" a "PPF30" ou D6 C3 C4). */
PatchFormat patch_detect(const uint8_t *data, size_t size);

/* Aplica o patch em src. A saída (alocada; liberar com free) vai para *out.
 * header_skip só vale para IPS: deslocamentos do patch que contam um header
 * de copiador que a ROM não tem. */
PatchStatus patch_apply(const uint8_t *patch, size_t patch_size, const uint8_t *src, size_t src_size,
                        size_t header_skip, uint8_t **out, size_t *out_size);

const char *patch_status_text(PatchStatus s);

uint32_t patch_crc32(const uint8_t *data, size_t size);

#ifdef __cplusplus
}
#endif

#endif

#ifndef MMX_CORE_UTIL_SHA256_H
#define MMX_CORE_UTIL_SHA256_H

/* SHA-256 (FIPS 180-4). Implementação própria, sem dependências. */

#include <stddef.h>
#include <stdint.h>

#define SHA256_DIGEST_SIZE 32
#define SHA256_HEX_SIZE (SHA256_DIGEST_SIZE * 2 + 1)

typedef struct Sha256 {
  uint32_t state[8];
  uint64_t total_len;
  uint8_t block[64];
  size_t block_len;
} Sha256;

void sha256_init(Sha256 *ctx);
void sha256_update(Sha256 *ctx, const void *data, size_t len);
void sha256_final(Sha256 *ctx, uint8_t out[SHA256_DIGEST_SIZE]);

/* Atalho para um buffer inteiro. */
void sha256(const void *data, size_t len, uint8_t out[SHA256_DIGEST_SIZE]);

/* Converte o digest em hexadecimal minúsculo, terminado em '\0'. */
void sha256_to_hex(const uint8_t digest[SHA256_DIGEST_SIZE], char out[SHA256_HEX_SIZE]);

#endif

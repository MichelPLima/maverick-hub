/* Vetores de teste do NIST (FIPS 180-4, exemplos do CSRC). */

#include <stdlib.h>

#include "test_main.h"
#include "util/sha256.h"

static void hex_of(const void *data, size_t len, char out[SHA256_HEX_SIZE]) {
  uint8_t digest[SHA256_DIGEST_SIZE];
  sha256(data, len, digest);
  sha256_to_hex(digest, out);
}

static void test_known_vectors(void) {
  char hex[SHA256_HEX_SIZE];

  hex_of("", 0, hex);
  CHECK_STR(hex, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");

  hex_of("abc", 3, hex);
  CHECK_STR(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

  const char *two_blocks = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
  hex_of(two_blocks, strlen(two_blocks), hex);
  CHECK_STR(hex, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");

  const char *long_msg =
      "abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmnhijklmnoijklmnopjklmnopq"
      "klmnopqrlmnopqrsmnopqrstnopqrstu";
  hex_of(long_msg, strlen(long_msg), hex);
  CHECK_STR(hex, "cf5b16a778af8380036ce59e7b0492370b249b11e8f07a51afac45037afee9d1");
}

/* Um milhão de 'a', alimentado em pedaços irregulares para exercitar o buffer. */
static void test_million_a_incremental(void) {
  enum { kTotal = 1000000 };
  char *data = (char *)malloc(kTotal);
  memset(data, 'a', kTotal);

  Sha256 ctx;
  sha256_init(&ctx);
  size_t pos = 0, step = 1;
  while (pos < kTotal) {
    size_t n = step;
    if (n > kTotal - pos) n = kTotal - pos;
    sha256_update(&ctx, data + pos, n);
    pos += n;
    step = step * 7 % 131 + 1;
  }
  uint8_t digest[SHA256_DIGEST_SIZE];
  sha256_final(&ctx, digest);
  char hex[SHA256_HEX_SIZE];
  sha256_to_hex(digest, hex);
  CHECK_STR(hex, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");

  /* E o mesmo resultado de uma vez só. */
  hex_of(data, kTotal, hex);
  CHECK_STR(hex, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
  free(data);
}

/* Tamanhos em volta da fronteira de 55/56/64 bytes do padding. */
static void test_padding_boundaries(void) {
  static const struct {
    size_t len;
    const char *hex;
  } kCases[] = {
      {55, "9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318"},
      {56, "b35439a4ac6f0948b6d6f9e3c6af0f5f590ce20f1bde7090ef7970686ec6738a"},
      {63, "7d3e74a05d7db15bce4ad9ec0658ea98e3f06eeecf16b4c6fff2da457ddc2f34"},
      {64, "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb"},
  };
  char data[64];
  memset(data, 'a', sizeof(data));
  for (size_t i = 0; i < sizeof(kCases) / sizeof(kCases[0]); i++) {
    char hex[SHA256_HEX_SIZE];
    hex_of(data, kCases[i].len, hex);
    CHECK_STR(hex, kCases[i].hex);
  }
}

int main(void) {
  test_known_vectors();
  test_million_a_incremental();
  test_padding_boundaries();
  return TEST_RESULT();
}

/*
 * Testes do rom_verify com dados sintéticos (nenhuma ROM real envolvida).
 * Recebe como argumento uma pasta temporária onde pode escrever arquivos.
 */

#include <stdlib.h>

#include "launcher/rom_verify.h"
#include "test_main.h"

static char g_tmp_dir[512];

static void tmp_path(char *out, size_t out_size, const char *name) {
  snprintf(out, out_size, "%s/%s", g_tmp_dir, name);
}

static void write_file(const char *path, const void *data, size_t len) {
  FILE *f = fopen(path, "wb");
  if (!f) {
    fprintf(stderr, "não foi possível criar %s\n", path);
    exit(2);
  }
  fwrite(data, 1, len, f);
  fclose(f);
}

static void write_text(const char *path, const char *text) { write_file(path, text, strlen(text)); }

/* "ROM" falsa de 2 KiB com conteúdo determinístico. */
enum { kFakeRomSize = 2048 };
static uint8_t g_fake_rom[kFakeRomSize];

static void make_spec_for_fake_rom(RomSpec *spec) {
  memset(spec, 0, sizeof(*spec));
  spec->size = kFakeRomSize;
  uint8_t digest[SHA256_DIGEST_SIZE];
  sha256(g_fake_rom, kFakeRomSize, digest);
  sha256_to_hex(digest, spec->sha256);
}

static void test_buffer_ok(void) {
  RomSpec spec;
  make_spec_for_fake_rom(&spec);
  RomVerifyResult r;
  CHECK(rom_verify_buffer(g_fake_rom, kFakeRomSize, &spec, &r) == ROM_VERIFY_OK);
  CHECK(!r.had_copier_header);
  CHECK(r.file_size == kFakeRomSize);
  CHECK_STR(r.sha256, spec.sha256);
}

static void test_buffer_with_copier_header(void) {
  RomSpec spec;
  make_spec_for_fake_rom(&spec);
  uint8_t *with_header = (uint8_t *)malloc(kFakeRomSize + ROM_COPIER_HEADER_SIZE);
  memset(with_header, 0xAA, ROM_COPIER_HEADER_SIZE);
  memcpy(with_header + ROM_COPIER_HEADER_SIZE, g_fake_rom, kFakeRomSize);

  RomVerifyResult r;
  CHECK(rom_verify_buffer(with_header, kFakeRomSize + ROM_COPIER_HEADER_SIZE, &spec, &r) ==
        ROM_VERIFY_OK);
  CHECK(r.had_copier_header);
  CHECK(r.file_size == kFakeRomSize + ROM_COPIER_HEADER_SIZE);
  free(with_header);
}

static void test_buffer_mismatches(void) {
  RomSpec spec;
  make_spec_for_fake_rom(&spec);
  RomVerifyResult r;

  uint8_t changed[kFakeRomSize];
  memcpy(changed, g_fake_rom, kFakeRomSize);
  changed[1000] ^= 1;
  CHECK(rom_verify_buffer(changed, kFakeRomSize, &spec, &r) == ROM_VERIFY_HASH_MISMATCH);

  CHECK(rom_verify_buffer(g_fake_rom, kFakeRomSize - 1024, &spec, &r) == ROM_VERIFY_SIZE_MISMATCH);
}

static void test_spec_load(void) {
  char path[600];
  tmp_path(path, sizeof(path), "rom_ok.toml");
  write_text(path,
             "# comentário\n"
             "[outra]\n"
             "sha256 = \"nao-e-desta-secao\"\n"
             "\n"
             "[rom]\n"
             "title = \"Jogo # com cerquilha \\\"entre aspas\\\"\"  # comentário no fim\n"
             "region = \"USA\"\n"
             "revision = 1\n"
             "format = \"sfc\"\n"
             "size = 1_572_864\n"
             "sha256 = \"B8F70A6E7FB93819F79693578887E2C11E196BDF1AC6DDC7CB924B1AD0BE2D32\"\n");

  RomSpec spec;
  char err[256] = "";
  CHECK(rom_spec_load(path, &spec, err, sizeof(err)));
  if (err[0]) fprintf(stderr, "  erro: %s\n", err);
  CHECK_STR(spec.title, "Jogo # com cerquilha \"entre aspas\"");
  CHECK_STR(spec.region, "USA");
  CHECK(spec.revision == 1);
  CHECK(spec.size == 1572864);
  CHECK_STR(spec.sha256, "b8f70a6e7fb93819f79693578887e2c11e196bdf1ac6ddc7cb924b1ad0be2d32");
}

static void test_spec_load_errors(void) {
  static const char *kBad[] = {
      "[rom]\nsize = 10\n",                                   /* sem sha256 */
      "[rom]\nsha256 = \"" "00000000000000000000000000000000"
      "00000000000000000000000000000000" "\"\n",              /* sem size */
      "[rom]\nsize = 10\nsha256 = \"abc\"\n",                 /* hash curto */
      "[rom]\nsize = dez\nsha256 = \"abc\"\n",                /* size inválido */
      "[rom\nsize = 10\n",                                    /* seção quebrada */
      "[rom]\ntitle = sem aspas\n",                           /* string inválida */
  };
  char path[600];
  tmp_path(path, sizeof(path), "rom_bad.toml");
  for (size_t i = 0; i < sizeof(kBad) / sizeof(kBad[0]); i++) {
    write_text(path, kBad[i]);
    RomSpec spec;
    char err[256] = "";
    bool loaded = rom_spec_load(path, &spec, err, sizeof(err));
    if (loaded) fprintf(stderr, "  caso %zu deveria falhar\n", i);
    CHECK(!loaded);
    CHECK(err[0] != '\0');
  }

  RomSpec spec;
  char err[256] = "";
  tmp_path(path, sizeof(path), "nao_existe.toml");
  CHECK(!rom_spec_load(path, &spec, err, sizeof(err)));
}

static void test_verify_file(void) {
  RomSpec spec;
  make_spec_for_fake_rom(&spec);
  char path[600];
  tmp_path(path, sizeof(path), "fake.sfc");
  write_file(path, g_fake_rom, kFakeRomSize);

  RomVerifyResult r;
  CHECK(rom_verify_file(path, &spec, &r) == ROM_VERIFY_OK);

  tmp_path(path, sizeof(path), "nao_existe.sfc");
  CHECK(rom_verify_file(path, &spec, &r) == ROM_VERIFY_IO_ERROR);
}

int main(int argc, char **argv) {
  if (argc != 2) {
    fprintf(stderr, "uso: test_rom_verify <pasta temporária>\n");
    return 2;
  }
  snprintf(g_tmp_dir, sizeof(g_tmp_dir), "%s", argv[1]);
  for (int i = 0; i < kFakeRomSize; i++) g_fake_rom[i] = (uint8_t)(i * 31 + 7);

  test_buffer_ok();
  test_buffer_with_copier_header();
  test_buffer_mismatches();
  test_spec_load();
  test_spec_load_errors();
  test_verify_file();
  return TEST_RESULT();
}

/*
 * Testes de patches (IPS e BPS feitos aqui mesmo) e da leitura e instalação de
 * mods numa pasta temporária. Nenhuma ROM real envolvida.
 */
#include <stdint.h>
#include <stdlib.h>

#include "mods/mods.h"
#include "mods/patch.h"
#include "test_main.h"
#include "util/fs.h"

static char g_tmp[512];

static uint8_t g_buf[4096];
static size_t g_len;

static void put(const void *d, size_t n) {
  memcpy(g_buf + g_len, d, n);
  g_len += n;
}
static void put8(uint8_t v) { g_buf[g_len++] = v; }
static void put_varint(uint64_t v) {
  for (;;) {
    uint8_t x = v & 0x7F;
    v >>= 7;
    if (!v) {
      put8(0x80 | x);
      break;
    }
    put8(x);
    v--;
  }
}
static void put_le32(uint32_t v) {
  for (int i = 0; i < 4; i++) put8((uint8_t)(v >> (8 * i)));
}

static uint8_t g_src[64];

static void test_ips(void) {
  g_len = 0;
  put("PATCH", 5);
  put("\x00\x00\x05\x00\x03" "abc", 8);         /* 5..7 = abc */
  put("\x00\x00\x40\x00\x00\x00\x04\x7E", 8);   /* 64..67 = 7E (aumenta) */
  put("EOF", 3);
  uint8_t *out = NULL;
  size_t n = 0;
  CHECK(patch_detect(g_buf, g_len) == PATCH_FORMAT_IPS);
  CHECK(patch_apply(g_buf, g_len, g_src, sizeof(g_src), 0, &out, &n) == PATCH_OK);
  CHECK(n == 68);
  if (out && n == 68) {
    CHECK(memcmp(out, g_src, 5) == 0);
    CHECK(memcmp(out + 5, "abc", 3) == 0);
    CHECK(memcmp(out + 8, g_src + 8, 56) == 0);
    CHECK(out[64] == 0x7E && out[67] == 0x7E);
  }
  free(out);

  /* Com header de copiador: os deslocamentos contam 512 bytes a mais. */
  g_len = 0;
  put("PATCH", 5);
  put("\x00\x02\x01\x00\x02" "zz", 7); /* 0x201 -> 1 */
  put("EOF", 3);
  out = NULL;
  CHECK(patch_apply(g_buf, g_len, g_src, sizeof(g_src), 512, &out, &n) == PATCH_OK);
  CHECK(n == sizeof(g_src) && out && out[1] == 'z' && out[2] == 'z' && out[0] == g_src[0]);
  free(out);

  /* Truncado no meio de um registro. */
  g_len = 0;
  put("PATCH", 5);
  put("\x00\x00\x05\x00\x09" "ab", 7);
  out = NULL;
  CHECK(patch_apply(g_buf, g_len, g_src, sizeof(g_src), 0, &out, &n) == PATCH_BAD_FORMAT);
  CHECK(out == NULL);
}

static size_t make_bps(const uint8_t *src, size_t src_n, uint8_t *target, size_t *target_n) {
  /* Alvo: src[0..9] + ABCD + src[14..63] + ABCD. */
  memcpy(target, src, 10);
  memcpy(target + 10, "ABCD", 4);
  memcpy(target + 14, src + 14, 50);
  memcpy(target + 64, "ABCD", 4);
  *target_n = 68;
  g_len = 0;
  put("BPS1", 4);
  put_varint(src_n);
  put_varint(*target_n);
  put_varint(0);
  put_varint(((10 - 1) << 2) | 0); /* SourceRead 10 */
  put_varint(((4 - 1) << 2) | 1);  /* TargetRead 4 */
  put("ABCD", 4);
  put_varint(((50 - 1) << 2) | 2); /* SourceCopy 50, delta +14 */
  put_varint(14 << 1);
  put_varint(((4 - 1) << 2) | 3); /* TargetCopy 4, delta +10 */
  put_varint(10 << 1);
  put_le32(patch_crc32(src, src_n));
  put_le32(patch_crc32(target, *target_n));
  put_le32(patch_crc32(g_buf, g_len));
  return g_len;
}

static void test_bps(void) {
  uint8_t target[128];
  size_t tn;
  size_t pn = make_bps(g_src, sizeof(g_src), target, &tn);
  uint8_t *out = NULL;
  size_t n = 0;
  CHECK(patch_detect(g_buf, pn) == PATCH_FORMAT_BPS);
  CHECK(patch_apply(g_buf, pn, g_src, sizeof(g_src), 0, &out, &n) == PATCH_OK);
  CHECK(n == tn && out && memcmp(out, target, tn) == 0);
  free(out);

  /* Outra ROM: recusado pelo CRC da origem. */
  uint8_t other[64];
  memcpy(other, g_src, sizeof(other));
  other[3] ^= 1;
  out = NULL;
  CHECK(patch_apply(g_buf, pn, other, sizeof(other), 0, &out, &n) == PATCH_WRONG_SOURCE);
  CHECK(out == NULL);

  /* Patch corrompido: recusado pelo CRC dele. */
  g_buf[6] ^= 0x10;
  CHECK(patch_apply(g_buf, pn, g_src, sizeof(g_src), 0, &out, &n) == PATCH_BAD_FORMAT);
}

static void write_path(const char *rel, const void *data, size_t n) {
  char p[1024];
  fs_join(p, sizeof(p), g_tmp, rel);
  if (!fs_write_all(p, data, n)) {
    fprintf(stderr, "não foi possível criar %s\n", p);
    exit(2);
  }
}

static void mkdir_rel(const char *rel) {
  char p[1024];
  fs_join(p, sizeof(p), g_tmp, rel);
  CHECK(fs_mkdirs(p));
}

static const Mod *find_kind(const ModList *l, ModKind k, const char *id) { return mods_find(l, k, id); }

static void test_scan_install(void) {
  char root[1024];
  fs_join(root, sizeof(root), g_tmp, "mods");
  fs_remove_tree(root);
  char src_dir[1024];
  fs_join(src_dir, sizeof(src_dir), g_tmp, "entrada");
  fs_remove_tree(src_dir);

  ModList l;
  memset(&l, 0, sizeof(l));
  mods_scan(root, &l); /* pasta ainda não existe */
  CHECK(l.count == 0);

  mkdir_rel("mods/Pacote/Sub");
  mkdir_rel("mods/Ambos");
  write_path("mods/Pacote/Sub/jogo-1.pcm", "MSU1", 4);
  write_path("mods/Pacote/Sub/jogo-2.pcm", "MSU1", 4);
  write_path("mods/Pacote/Sub/leia.txt", "oi", 2);
  write_path("mods/Ambos/x-1.pcm", "MSU1", 4);
  uint8_t target[128];
  size_t tn, pn = make_bps(g_src, sizeof(g_src), target, &tn);
  write_path("mods/Ambos/trad.bps", g_buf, pn);
  write_path("mods/solto.ips", "PATCHEOF", 8);
  write_path("mods/falso.ips", "nada disso", 10);

  mods_scan(root, &l);
  CHECK(l.count == 4);
  CHECK(mods_count(&l, MOD_MUSIC) == 2);
  CHECK(mods_count(&l, MOD_PATCH) == 2);
  const Mod *m = find_kind(&l, MOD_MUSIC, "Pacote");
  CHECK(m != NULL);
  if (m) {
    CHECK_STR(m->prefix, "jogo");
    CHECK(m->tracks == 2);
    CHECK(strstr(m->path, "Sub") != NULL);
  }
  m = find_kind(&l, MOD_MUSIC, "Ambos");
  CHECK(m && m->tracks == 1 && strcmp(m->prefix, "x") == 0);
  m = find_kind(&l, MOD_PATCH, "Ambos/trad.bps");
  CHECK(m && strcmp(m->name, "Ambos") == 0);
  m = find_kind(&l, MOD_PATCH, "solto.ips");
  CHECK(m && strcmp(m->name, "solto") == 0);
  CHECK(find_kind(&l, MOD_PATCH, "falso.ips") == NULL);

  /* Instalação: pasta copiada (nome repetido ganha " (2)") e patch solto. */
  mkdir_rel("entrada/Pacote/musicas");
  write_path("entrada/Pacote/musicas/mmx-3.pcm", "MSU1", 4);
  write_path("entrada/novo.ips", "PATCHEOF", 8);
  write_path("entrada/nada.txt", "x", 1);
  char name[256], p[1024];
  fs_join(p, sizeof(p), src_dir, "Pacote");
  CHECK(mods_install(root, p, false, name, sizeof(name)) == MOD_INSTALL_OK);
  CHECK_STR(name, "Pacote (2)");
  CHECK(fs_is_dir(p)); /* copiou, não moveu */
  fs_join(p, sizeof(p), src_dir, "novo.ips");
  CHECK(mods_install(root, p, true, name, sizeof(name)) == MOD_INSTALL_OK);
  CHECK_STR(name, "novo.ips");
  CHECK(!fs_exists(p)); /* moveu */
  fs_join(p, sizeof(p), src_dir, "nada.txt");
  CHECK(mods_install(root, p, false, name, sizeof(name)) == MOD_INSTALL_NOT_MOD);

  mods_scan(root, &l);
  m = find_kind(&l, MOD_MUSIC, "Pacote (2)");
  CHECK(m && m->tracks == 1 && strcmp(m->prefix, "mmx") == 0);
  CHECK(find_kind(&l, MOD_PATCH, "novo.ips") != NULL);
  mods_free(&l);
  fs_remove_tree(root);
  fs_remove_tree(src_dir);
  CHECK(!fs_exists(root));
}

int main(int argc, char **argv) {
  if (argc != 2) {
    fprintf(stderr, "uso: test_mods <pasta temporária>\n");
    return 2;
  }
  snprintf(g_tmp, sizeof(g_tmp), "%s", argv[1]);
  for (int i = 0; i < 64; i++) g_src[i] = (uint8_t)(i * 37 + 3);
  test_ips();
  test_bps();
  test_scan_install();
  return TEST_RESULT();
}

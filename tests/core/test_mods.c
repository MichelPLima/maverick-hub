/*
 * Testes de patches (IPS, BPS, PPF e xdelta feitos aqui mesmo) e da leitura e instalação de
 * mods numa pasta temporária. Nenhuma ROM real envolvida.
 */
#include <stdint.h>
#include <stdlib.h>

#include "mods/lzma2.h"
#include "mods/mods.h"
#include "mods/patch.h"
#include "mods/ppf.h"
#include "mods/vcdiff.h"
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

/* Cabeçalho das três versões, com o bloco de conferência na 2 e na 3. */
static void ppf_head(int version, const uint8_t *block, bool undo) {
  char head[6] = {'P', 'P', 'F', (char)('0' + version), '0', (char)(version - 1)};
  g_len = 0;
  put(head, 6);
  for (int i = 0; i < 50; i++) put8(' ');
  if (version == 2) put_le32(123456);
  if (version == 3) {
    put8(0);
    put8(block != NULL);
    put8(undo);
    put8(0);
  }
  if (block) put(block, PPF_BLOCK);
}
static void ppf_record(int version, uint32_t at, const char *data, bool undo) {
  size_t n = strlen(data);
  put_le32(at);
  if (version == 3) put_le32(0);
  put8((uint8_t)n);
  put(data, n);
  if (undo) put("????????", n);
}

static void test_ppf(void) {
  static uint8_t block[PPF_BLOCK];
  uint8_t img[64], part[8];
  uint64_t at;
  for (int i = 0; i < PPF_BLOCK; i++) block[i] = (uint8_t)(i * 7);
  for (int v = 1; v <= 3; v++) {
    bool undo = v == 3;
    ppf_head(v, v > 1 ? block : NULL, undo);
    /* Fora de ordem, e o segundo por cima do primeiro. */
    ppf_record(v, 40, "zzzz", undo);
    ppf_record(v, 10, "abcdef", undo);
    ppf_record(v, 12, "XY", undo);
    if (v > 1) put("@BEGIN_FILE_ID.DIZtexto@END_FILE_ID.DIZ", 39);
    CHECK(patch_detect(g_buf, g_len) == PATCH_FORMAT_PPF);
    PpfPatch *p = ppf_open(g_buf, g_len);
    CHECK(p != NULL);
    if (!p) continue;
    const uint8_t *original = ppf_original(p, &at);
    CHECK(v == 1 ? original == NULL : original && memcmp(original, block, PPF_BLOCK) == 0);
    CHECK(at == 0x9320);
    CHECK(ppf_end(p) == 44);
    memcpy(img, g_src, 64);
    ppf_apply(p, 0, img, 64);
    CHECK(memcmp(img + 10, "abXYef", 6) == 0 && memcmp(img + 40, "zzzz", 4) == 0);
    CHECK(memcmp(img, g_src, 10) == 0 && memcmp(img + 16, g_src + 16, 24) == 0 && memcmp(img + 44, g_src + 44, 20) == 0);
    /* Lido aos pedaços, dá na mesma. */
    for (int i = 0; i < 64; i += 8) {
      memcpy(part, g_src + i, 8);
      ppf_apply(p, (uint64_t)i, part, 8);
      CHECK(memcmp(part, img + i, 8) == 0);
    }
    ppf_free(p);
  }
  g_len -= 41; /* cortado no meio do último registro */
  CHECK(ppf_open(g_buf, g_len) == NULL);
  ppf_head(3, NULL, false); /* sem registro nenhum */
  CHECK(ppf_open(g_buf, g_len) == NULL);
}

/* --- xdelta ------------------------------------------------------------------- */

/* O texto de expected_text, num .xz. */
static const uint8_t k_xz[] = {
    0xFD, 0x37, 0x7A, 0x58, 0x5A, 0x00, 0x00, 0x00, 0xFF, 0x12, 0xD9, 0x41, 0x02, 0x00, 0x21, 0x01, 0x08, 0x00,
    0x00, 0x00, 0xD8, 0x0F, 0x23, 0x13, 0xE0, 0x02, 0x36, 0x00, 0xDF, 0x5D, 0x00, 0x18, 0x08, 0x0A, 0xE6, 0xBA,
    0x44, 0xE4, 0x22, 0xD5, 0xED, 0xF5, 0x7E, 0x8C, 0x1E, 0x70, 0x81, 0x6A, 0x5D, 0x98, 0x69, 0x88, 0x65, 0xA8,
    0x90, 0xED, 0x21, 0x0C, 0x59, 0xE0, 0x6D, 0x60, 0x11, 0x6A, 0x84, 0x6C, 0xA4, 0x2A, 0x97, 0x08, 0xCC, 0x84,
    0xDB, 0xE7, 0xB1, 0x78, 0xB9, 0x74, 0xD3, 0x22, 0xAA, 0x5B, 0x35, 0xE1, 0xF6, 0x97, 0x42, 0x87, 0x85, 0xD1,
    0x06, 0xBA, 0x05, 0x82, 0x61, 0x0E, 0x36, 0x90, 0x0B, 0xB5, 0x0E, 0x77, 0xD5, 0x3E, 0x94, 0x90, 0x2F, 0x25,
    0xD0, 0x1F, 0x97, 0xA3, 0x69, 0x89, 0xEF, 0x05, 0x07, 0x8C, 0xA5, 0x4A, 0x44, 0x30, 0x02, 0x2B, 0x83, 0x03,
    0xA2, 0xA3, 0x3B, 0xA2, 0x56, 0x2F, 0xFB, 0x31, 0x30, 0x2C, 0xA4, 0xA2, 0x21, 0xCF, 0x21, 0xB8, 0xEE, 0x62,
    0xA1, 0xF9, 0xE1, 0xBD, 0xFD, 0xD7, 0x88, 0x30, 0xAB, 0x38, 0x84, 0x50, 0x27, 0x8B, 0xF0, 0x70, 0x4D, 0x10,
    0x06, 0xA3, 0x79, 0xC4, 0x32, 0x6C, 0xD2, 0x04, 0x58, 0xE0, 0x27, 0xFD, 0x88, 0x29, 0xB9, 0xA8, 0x20, 0x5F,
    0xA7, 0x0C, 0x21, 0xC3, 0x5B, 0x4F, 0x1A, 0xDF, 0xD0, 0x1F, 0x85, 0xDA, 0x34, 0xA8, 0xED, 0xF6, 0x22, 0xB0,
    0xC3, 0xF9, 0xD2, 0x82, 0xE9, 0x77, 0xF3, 0x95, 0x7C, 0x10, 0x2C, 0x41, 0xE0, 0x1A, 0x97, 0xC2, 0xC1, 0xCB,
    0x87, 0xB7, 0xF6, 0xA4, 0x2A, 0x8D, 0xF8, 0xE4, 0xA4, 0x68, 0x3E, 0x89, 0x9C, 0x98, 0xDC, 0xEF, 0xBC, 0x1F,
    0x72, 0x37, 0xA1, 0x41, 0xBE, 0x31, 0x0E, 0xC9, 0x93, 0x16, 0xC1, 0x1A, 0x49, 0x5D, 0x3D, 0xC0, 0x96, 0x29,
    0xF1, 0x93, 0x00, 0x00, 0x00, 0x01, 0xF3, 0x01, 0xB7, 0x04, 0x00, 0x00, 0x25, 0x48, 0x9F, 0xEA, 0xA8, 0x00,
    0x0A, 0xFC, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x59, 0x5A};

static size_t expected_text(uint8_t *out) {
  size_t n = 0;
  for (int i = 0; i < 40; i++) n += (size_t)sprintf((char *)out + n, "%d setor %d; ", i, i * i % 97);
  for (int i = 0; i < 64; i++) out[n++] = (uint8_t)i;
  return n;
}

static void test_lzma2(void) {
  uint8_t want[1024];
  size_t n = expected_text(want), used = 0;
  Lzma2 *z = lzma2_open_xz(k_xz, sizeof(k_xz), &used);
  CHECK(z != NULL);
  if (!z) return;
  const uint8_t *got = lzma2_piece(z, k_xz + used, sizeof(k_xz) - used, n);
  CHECK(got && memcmp(got, want, n) == 0);
  lzma2_free(z);
  /* Cortado, ou com outro tamanho: recusa sem ler fora. */
  for (size_t cut = used; cut < sizeof(k_xz) - 40; cut += 7) {
    z = lzma2_open_xz(k_xz, sizeof(k_xz), &used);
    CHECK(z && !lzma2_piece(z, k_xz + used, cut - used, n));
    lzma2_free(z);
  }
  z = lzma2_open_xz(k_xz, sizeof(k_xz), &used);
  CHECK(z && !lzma2_piece(z, k_xz + used, sizeof(k_xz) - used, n - 1));
  lzma2_free(z);
  CHECK(lzma2_open_xz(k_xz + 1, sizeof(k_xz) - 1, &used) == NULL);
}

static void put_number(uint32_t v) {
  for (int s = 28; s > 0; s -= 7)
    if (v >> s) put8((uint8_t)(0x80 | (v >> s & 127)));
  put8(v & 127);
}

typedef struct Target {
  uint8_t data[2048];
  size_t n;
  uint32_t copies;
} Target;
static bool source_read(void *user, uint64_t at, uint8_t *buf, size_t n) {
  (void)user;
  if (at > sizeof(g_src) || n > sizeof(g_src) - at) return false;
  memcpy(buf, g_src + at, n);
  return true;
}
static void source_copied(void *user, uint64_t to, uint64_t from, size_t n) {
  Target *t = (Target *)user;
  t->copies += (uint32_t)(to * 10000 + from * 100 + n);
}
static bool window_out(void *user, uint64_t at, const uint8_t *data, size_t n) {
  Target *t = (Target *)user;
  CHECK(at == t->n);
  if (t->n + n > sizeof(t->data)) return false;
  memcpy(t->data + t->n, data, n);
  t->n += n;
  return true;
}

static uint32_t adler(const uint8_t *d, size_t n) {
  uint32_t a = 1, b = 0;
  for (size_t i = 0; i < n; i++) {
    a = (a + d[i]) % 65521;
    b = (b + a) % 65521;
  }
  return b << 16 | a;
}

/* Uma janela: segmento 0 a 63 da origem, e as três seções. */
static void put_window(const uint8_t *want, size_t made, int packed, const uint8_t *data, size_t data_n,
                       const uint8_t *inst, size_t inst_n, const uint8_t *addr, size_t addr_n) {
  uint32_t sum = adler(want, made);
  put8(5);
  put_number(64);
  put_number(0);
  put_number(0); /* o tamanho do resto, que ninguém usa */
  put_number((uint32_t)made);
  put8((uint8_t)packed);
  put_number((uint32_t)data_n);
  put_number((uint32_t)inst_n);
  put_number((uint32_t)addr_n);
  for (int s = 24; s >= 0; s -= 8) put8((uint8_t)(sum >> s));
  put(data, data_n);
  put(inst, inst_n);
  put(addr, addr_n);
}

static void test_vcdiff(void) {
  static Target t;
  const VcdiffIo io = {&t, source_read, source_copied, window_out};
  /* src[0..9] ABCD src[14..63] ABCD xxxxx; e, na segunda janela, o texto. */
  uint8_t want[128], text[1024], pack[1024];
  size_t made = 73, text_n = expected_text(text);
  memcpy(want, g_src, 10);
  memcpy(want + 10, "ABCD", 4);
  memcpy(want + 14, g_src + 14, 50);
  memcpy(want + 64, "ABCDxxxxx", 9);
  const uint8_t inst[] = {19 + 7, 5 /* ADD 4 */, 19, 50, 19 + 16 * 1 + 1, 0, 5};
  const uint8_t addr[] = {0, 14, 54 /* 64 + 64 - 54 = o décimo byte feito aqui */};
  const uint8_t text_inst[] = {1, (uint8_t)(0x80 | text_n >> 7), (uint8_t)(text_n & 127)};
  pack[0] = (uint8_t)(0x80 | text_n >> 7);
  pack[1] = (uint8_t)(text_n & 127);
  memcpy(pack + 2, k_xz, sizeof(k_xz));
  g_len = 0;
  put("\xD6\xC3\xC4\0\x05\x02", 6); /* LZMA, com texto do programa */
  put_number(3);
  put("abc", 3);
  const size_t head = g_len;
  put_window(want, made, 0, (const uint8_t *)"ABCDx", 5, inst, sizeof(inst), addr, sizeof(addr));
  const size_t first = g_len;
  put_window(text, text_n, 1, pack, sizeof(k_xz) + 2, text_inst, sizeof(text_inst), addr, 0);
  CHECK(patch_detect(g_buf, g_len) == PATCH_FORMAT_XDELTA && vcdiff_detect(g_buf, g_len));
  CHECK(vcdiff_apply(g_buf, g_len, &io) == PATCH_OK);
  CHECK(t.n == made + text_n && memcmp(t.data, want, made) == 0 && memcmp(t.data + made, text, text_n) == 0);
  CHECK(t.copies == 10 + 141450);
  /* Cortado em qualquer lugar: nunca aceita, nem lê fora. */
  for (size_t cut = 0; cut < g_len; cut++) {
    if (cut == first) continue; /* uma janela inteira é um patch menor */
    t.n = 0;
    CHECK(vcdiff_apply(g_buf, cut, &io) != PATCH_OK);
  }
  /* Bytes trocados: a soma ou o formato acusam. */
  for (size_t i = head + 1; i < first; i++) {
    t.n = 0;
    g_buf[i] ^= 0x15;
    PatchStatus st = vcdiff_apply(g_buf, first, &io);
    if (i != head + 3) CHECK(st != PATCH_OK || memcmp(t.data, want, made) == 0);
    g_buf[i] ^= 0x15;
  }
  /* Outra origem. */
  g_src[20] ^= 1;
  t.n = 0;
  CHECK(vcdiff_apply(g_buf, g_len, &io) == PATCH_WRONG_SOURCE);
  g_src[20] ^= 1;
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
  mods_scan(root, false, &l); /* pasta ainda não existe */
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

  mods_scan(root, false, &l);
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
  CHECK(mods_install(root, false, p, false, name, sizeof(name)) == MOD_INSTALL_OK);
  CHECK_STR(name, "Pacote (2)");
  CHECK(fs_is_dir(p)); /* copiou, não moveu */
  fs_join(p, sizeof(p), src_dir, "novo.ips");
  CHECK(mods_install(root, false, p, true, name, sizeof(name)) == MOD_INSTALL_OK);
  CHECK_STR(name, "novo.ips");
  CHECK(!fs_exists(p)); /* moveu */
  fs_join(p, sizeof(p), src_dir, "nada.txt");
  CHECK(mods_install(root, false, p, false, name, sizeof(name)) == MOD_INSTALL_NOT_MOD);

  mods_scan(root, false, &l);
  m = find_kind(&l, MOD_MUSIC, "Pacote (2)");
  CHECK(m && m->tracks == 1 && strcmp(m->prefix, "mmx") == 0);
  CHECK(find_kind(&l, MOD_PATCH, "novo.ips") != NULL);

  /* Num jogo em disco, só .ppf e .xdelta contam. */
  ppf_head(1, NULL, false);
  ppf_record(1, 0, "a", false);
  write_path("entrada/disco.ppf", g_buf, g_len);
  fs_join(p, sizeof(p), src_dir, "disco.ppf");
  CHECK(!mods_is_candidate(p, false) && mods_is_candidate(p, true));
  CHECK(mods_install(root, true, p, false, name, sizeof(name)) == MOD_INSTALL_OK);
  fs_join(p, sizeof(p), src_dir, "Pacote");
  CHECK(!mods_is_candidate(p, true));
  mkdir_rel("mods/Mod");
  write_path("mods/Mod/leia.txt", "oi", 2);
  write_path("mods/Mod/Mod v1.xdelta", "\xD6\xC3\xC4\0\0", 5);
  mods_scan(root, true, &l);
  CHECK(l.count == 2 && find_kind(&l, MOD_PATCH, "disco.ppf") != NULL);
  m = find_kind(&l, MOD_PATCH, "Mod/Mod v1.xdelta");
  CHECK(m && strcmp(m->name, "Mod") == 0);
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
  test_ppf();
  test_lzma2();
  test_vcdiff();
  test_scan_install();
  return TEST_RESULT();
}

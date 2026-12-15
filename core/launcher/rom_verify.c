#include "rom_verify.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------------ */
/* Leitura do rom.toml                                                       */
/* ------------------------------------------------------------------------ */

static char *trim(char *s) {
  while (*s && isspace((unsigned char)*s)) s++;
  char *end = s + strlen(s);
  while (end > s && isspace((unsigned char)end[-1])) end--;
  *end = '\0';
  return s;
}

/* Corta o comentário (#) que estiver fora de aspas. */
static void strip_comment(char *line) {
  bool in_string = false;
  for (char *p = line; *p; p++) {
    if (in_string && *p == '\\' && p[1]) {
      p++;
    } else if (*p == '"') {
      in_string = !in_string;
    } else if (*p == '#' && !in_string) {
      *p = '\0';
      return;
    }
  }
}

/* Decodifica uma string básica de TOML ("..."), com escapes \" e \\. */
static bool parse_string(const char *value, char *out, size_t out_size) {
  if (*value != '"') return false;
  size_t n = 0;
  const char *p = value + 1;
  for (; *p && *p != '"'; p++) {
    char c = *p;
    if (c == '\\') {
      p++;
      if (*p == '"' || *p == '\\') c = *p;
      else return false;
    }
    if (n + 1 >= out_size) return false;
    out[n++] = c;
  }
  if (*p != '"' || *trim((char *)p + 1) != '\0') return false;
  out[n] = '\0';
  return true;
}

static bool parse_integer(const char *value, long long *out) {
  char digits[32];
  size_t n = 0;
  for (const char *p = value; *p; p++) {
    if (*p == '_') continue; /* TOML permite 1_572_864 */
    if (n + 1 >= sizeof(digits)) return false;
    digits[n++] = *p;
  }
  digits[n] = '\0';
  if (n == 0) return false;
  char *end;
  errno = 0;
  long long v = strtoll(digits, &end, 0);
  if (errno != 0 || *end != '\0') return false;
  *out = v;
  return true;
}

static bool is_hex_sha256(const char *s) {
  if (strlen(s) != SHA256_DIGEST_SIZE * 2) return false;
  for (const char *p = s; *p; p++)
    if (!isxdigit((unsigned char)*p)) return false;
  return true;
}

/* Próxima linha do texto em line (sem a quebra). false no fim. */
static bool next_line(const char **text, char *line, size_t size) {
  const char *p = *text;
  if (!*p) return false;
  size_t n = 0;
  while (*p && *p != '\n') {
    if (n + 1 < size) line[n++] = *p;
    p++;
  }
  if (*p == '\n') p++;
  line[n] = '\0';
  *text = p;
  return true;
}

bool rom_spec_load(const char *path, RomSpec *spec, char *err, size_t err_size) {
  FILE *f = fopen(path, "rb");
  if (!f) {
    memset(spec, 0, sizeof(*spec));
    snprintf(err, err_size, "não foi possível abrir %s: %s", path, strerror(errno));
    return false;
  }
  char text[8192];
  size_t n = fread(text, 1, sizeof(text) - 1, f);
  fclose(f);
  text[n] = '\0';
  return rom_spec_parse(text, path, spec, err, err_size);
}

bool rom_spec_parse(const char *text, const char *path, RomSpec *spec, char *err, size_t err_size) {
  memset(spec, 0, sizeof(*spec));
  spec->revision = -1;

  char line[512];
  int line_no = 0;
  bool in_rom = false, have_size = false;
  bool ok = true;

  while (ok && next_line(&text, line, sizeof(line))) {
    line_no++;
    strip_comment(line);
    char *s = trim(line);
    if (*s == '\0') continue;

    if (*s == '[') {
      char *close = strchr(s, ']');
      if (!close) {
        snprintf(err, err_size, "%s:%d: seção sem ']'", path, line_no);
        ok = false;
        break;
      }
      *close = '\0';
      in_rom = strcmp(trim(s + 1), "rom") == 0;
      continue;
    }
    if (!in_rom) continue;

    char *eq = strchr(s, '=');
    if (!eq) {
      snprintf(err, err_size, "%s:%d: esperado chave = valor", path, line_no);
      ok = false;
      break;
    }
    *eq = '\0';
    const char *key = trim(s);
    const char *value = trim(eq + 1);
    long long number;

    if (strcmp(key, "title") == 0) {
      ok = parse_string(value, spec->title, sizeof(spec->title));
    } else if (strcmp(key, "region") == 0) {
      ok = parse_string(value, spec->region, sizeof(spec->region));
    } else if (strcmp(key, "sha256") == 0) {
      ok = parse_string(value, spec->sha256, sizeof(spec->sha256)) && is_hex_sha256(spec->sha256);
      for (char *p = spec->sha256; *p; p++) *p = (char)tolower((unsigned char)*p);
    } else if (strcmp(key, "revision") == 0) {
      ok = parse_integer(value, &number) && number >= 0 && number < 100;
      spec->revision = (int)number;
    } else if (strcmp(key, "size") == 0) {
      ok = parse_integer(value, &number) && number > 0;
      spec->size = (size_t)number;
      have_size = ok;
    }
    /* Outras chaves (format etc.) são informativas e ficam ignoradas. */

    if (!ok) snprintf(err, err_size, "%s:%d: valor inválido para '%s'", path, line_no, key);
  }
  if (!ok) return false;

  if (spec->sha256[0] == '\0') {
    snprintf(err, err_size, "%s: [rom] sem sha256", path);
    return false;
  }
  if (!have_size) {
    snprintf(err, err_size, "%s: [rom] sem size", path);
    return false;
  }
  return true;
}

/* ------------------------------------------------------------------------ */
/* Conferência                                                               */
/* ------------------------------------------------------------------------ */

RomVerifyStatus rom_verify_buffer(const uint8_t *data, size_t len, const RomSpec *spec,
                                  RomVerifyResult *result) {
  memset(result, 0, sizeof(*result));
  result->file_size = len;

  if (len % 1024 == ROM_COPIER_HEADER_SIZE) {
    result->had_copier_header = true;
    data += ROM_COPIER_HEADER_SIZE;
    len -= ROM_COPIER_HEADER_SIZE;
  }

  uint8_t digest[SHA256_DIGEST_SIZE];
  sha256(data, len, digest);
  sha256_to_hex(digest, result->sha256);

  if (len != spec->size) result->status = ROM_VERIFY_SIZE_MISMATCH;
  else if (strcmp(result->sha256, spec->sha256) != 0) result->status = ROM_VERIFY_HASH_MISMATCH;
  else result->status = ROM_VERIFY_OK;
  return result->status;
}

RomVerifyStatus rom_verify_file(const char *path, const RomSpec *spec, RomVerifyResult *result) {
  memset(result, 0, sizeof(*result));
  result->status = ROM_VERIFY_IO_ERROR;

  FILE *f = fopen(path, "rb");
  if (!f) return result->status;

  /* ROMs de SNES têm no máximo alguns MiB: carrega tudo de uma vez. */
  const size_t kMaxRomSize = 16u * 1024u * 1024u;
  uint8_t *data = NULL;
  size_t len = 0;
  if (fseek(f, 0, SEEK_END) == 0) {
    long end = ftell(f);
    if (end >= 0 && (size_t)end <= kMaxRomSize && fseek(f, 0, SEEK_SET) == 0) {
      len = (size_t)end;
      data = (uint8_t *)malloc(len ? len : 1);
      if (data && fread(data, 1, len, f) != len) {
        free(data);
        data = NULL;
      }
    }
  }
  fclose(f);
  if (!data) return result->status;

  rom_verify_buffer(data, len, spec, result);
  free(data);
  return result->status;
}

const char *rom_verify_status_name(RomVerifyStatus status) {
  switch (status) {
    case ROM_VERIFY_OK: return "ok";
    case ROM_VERIFY_HASH_MISMATCH: return "hash diferente";
    case ROM_VERIFY_SIZE_MISMATCH: return "tamanho diferente";
    case ROM_VERIFY_IO_ERROR: return "erro de leitura";
  }
  return "desconhecido";
}

/*
 * IPS: "PATCH", registros (deslocamento de 3 bytes, tamanho de 2 bytes, dados;
 * tamanho 0 = repetição: 2 bytes de contagem e 1 de valor), "EOF" e, às vezes,
 * 3 bytes com o tamanho final (truncar).
 *
 * BPS (formato do byuu, descrito em "beat" e no bps_spec): "BPS1", números de
 * tamanho variável (7 bits por byte, último com o bit 7), tamanho da origem,
 * do destino e dos metadados, as ações até 12 bytes do fim e três CRC32: da
 * origem, do destino e do próprio patch.
 */
#include "mods/patch.h"

#include <stdlib.h>
#include <string.h>

#define MAX_OUT (64u << 20) /* 64 MiB: nenhuma ROM de SNES chega perto */

uint32_t patch_crc32(const uint8_t *data, size_t size) {
  static uint32_t table[256];
  static bool ready = false;
  if (!ready) {
    for (uint32_t i = 0; i < 256; i++) {
      uint32_t c = i;
      for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      table[i] = c;
    }
    ready = true;
  }
  uint32_t c = 0xFFFFFFFFu;
  for (size_t i = 0; i < size; i++) c = table[(c ^ data[i]) & 0xFF] ^ (c >> 8);
  return c ^ 0xFFFFFFFFu;
}

PatchFormat patch_detect(const uint8_t *data, size_t size) {
  if (size >= 8 && memcmp(data, "PATCH", 5) == 0) return PATCH_FORMAT_IPS;
  if (size >= 4 + 3 + 12 && memcmp(data, "BPS1", 4) == 0) return PATCH_FORMAT_BPS;
  if (size >= 5 && memcmp(data, "PPF", 3) == 0 && data[3] >= '1' && data[3] <= '3' && data[4] == '0')
    return PATCH_FORMAT_PPF;
  if (size >= 5 && memcmp(data, "\xD6\xC3\xC4", 4) == 0) return PATCH_FORMAT_XDELTA;
  return PATCH_FORMAT_NONE;
}

static PatchStatus apply_ips(const uint8_t *p, size_t n, const uint8_t *src, size_t src_size, size_t skip,
                             uint8_t **out, size_t *out_size) {
  /* Primeira passada: valida e acha o tamanho final. */
  size_t pos = 5, end = src_size;
  bool truncated = false;
  size_t trunc_size = 0;
  for (;;) {
    if (pos + 3 > n) return PATCH_BAD_FORMAT;
    if (memcmp(p + pos, "EOF", 3) == 0 && (pos + 3 == n || pos + 6 == n)) {
      if (pos + 6 == n) {
        truncated = true;
        trunc_size = (size_t)p[pos + 3] << 16 | (size_t)p[pos + 4] << 8 | p[pos + 5];
      }
      break;
    }
    if (pos + 5 > n) return PATCH_BAD_FORMAT;
    size_t off = (size_t)p[pos] << 16 | (size_t)p[pos + 1] << 8 | p[pos + 2];
    size_t len = (size_t)p[pos + 3] << 8 | p[pos + 4];
    pos += 5;
    if (len == 0) {
      if (pos + 3 > n) return PATCH_BAD_FORMAT;
      len = (size_t)p[pos] << 8 | p[pos + 1];
      pos += 3;
    } else {
      if (pos + len > n) return PATCH_BAD_FORMAT;
      pos += len;
    }
    if (off < skip) continue; /* escreve no header que a ROM não tem */
    if (off - skip + len > end) end = off - skip + len;
  }
  if (truncated) end = trunc_size >= skip ? trunc_size - skip : 0;
  if (end > MAX_OUT) return PATCH_TOO_BIG;

  uint8_t *dst = calloc(end ? end : 1, 1);
  if (!dst) return PATCH_NO_MEMORY;
  memcpy(dst, src, src_size < end ? src_size : end);
  pos = 5;
  while (memcmp(p + pos, "EOF", 3) != 0 || (pos + 3 != n && pos + 6 != n)) {
    size_t off = (size_t)p[pos] << 16 | (size_t)p[pos + 1] << 8 | p[pos + 2];
    size_t len = (size_t)p[pos + 3] << 8 | p[pos + 4];
    pos += 5;
    const uint8_t *data = NULL;
    uint8_t fill = 0;
    if (len == 0) {
      len = (size_t)p[pos] << 8 | p[pos + 1];
      fill = p[pos + 2];
      pos += 3;
    } else {
      data = p + pos;
      pos += len;
    }
    for (size_t i = 0; i < len; i++) {
      size_t at = off + i;
      if (at < skip || at - skip >= end) continue;
      dst[at - skip] = data ? data[i] : fill;
    }
  }
  *out = dst;
  *out_size = end;
  return PATCH_OK;
}

static bool read_varint(const uint8_t *p, size_t n, size_t *pos, uint64_t *v) {
  uint64_t data = 0, shift = 1;
  for (int k = 0; k < 10; k++) {
    if (*pos >= n) return false;
    uint8_t x = p[(*pos)++];
    data += (uint64_t)(x & 0x7F) * shift;
    if (x & 0x80) {
      *v = data;
      return true;
    }
    shift <<= 7;
    data += shift;
  }
  return false;
}

static uint32_t read_le32(const uint8_t *p) {
  return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static PatchStatus apply_bps(const uint8_t *p, size_t n, const uint8_t *src, size_t src_size, uint8_t **out,
                             size_t *out_size) {
  size_t body_end = n - 12;
  if (patch_crc32(p, n - 4) != read_le32(p + n - 4)) return PATCH_BAD_FORMAT;
  uint32_t src_crc = read_le32(p + n - 12), dst_crc = read_le32(p + n - 8);
  size_t pos = 4;
  uint64_t ssize, tsize, msize;
  if (!read_varint(p, body_end, &pos, &ssize) || !read_varint(p, body_end, &pos, &tsize) ||
      !read_varint(p, body_end, &pos, &msize))
    return PATCH_BAD_FORMAT;
  if (ssize != src_size || patch_crc32(src, src_size) != src_crc) return PATCH_WRONG_SOURCE;
  if (tsize > MAX_OUT) return PATCH_TOO_BIG;
  if (msize > body_end - pos) return PATCH_BAD_FORMAT;
  pos += (size_t)msize;

  uint8_t *dst = malloc(tsize ? (size_t)tsize : 1);
  if (!dst) return PATCH_NO_MEMORY;
  size_t outp = 0, src_rel = 0, dst_rel = 0;
  while (pos < body_end) {
    uint64_t cmd;
    if (!read_varint(p, body_end, &pos, &cmd)) goto bad;
    uint64_t len = (cmd >> 2) + 1;
    if (len > tsize - outp) goto bad;
    switch (cmd & 3) {
    case 0: /* SourceRead: mesmo lugar na origem */
      if (outp + len > src_size) goto bad;
      memcpy(dst + outp, src + outp, (size_t)len);
      break;
    case 1: /* TargetRead: bytes do patch */
      if (len > body_end - pos) goto bad;
      memcpy(dst + outp, p + pos, (size_t)len);
      pos += (size_t)len;
      break;
    case 2:   /* SourceCopy */
    case 3: { /* TargetCopy */
      uint64_t d;
      if (!read_varint(p, body_end, &pos, &d)) goto bad;
      int64_t delta = (int64_t)(d >> 1) * (d & 1 ? -1 : 1);
      size_t *rel = (cmd & 3) == 2 ? &src_rel : &dst_rel;
      int64_t at = (int64_t)*rel + delta;
      if (at < 0) goto bad;
      *rel = (size_t)at;
      if ((cmd & 3) == 2) {
        if (src_rel + len > src_size) goto bad;
        memcpy(dst + outp, src + src_rel, (size_t)len);
      } else {
        if (dst_rel >= outp) goto bad;
        /* Pode sobrepor (repetição): byte a byte. */
        for (uint64_t i = 0; i < len; i++) dst[outp + i] = dst[dst_rel + i];
      }
      *rel += (size_t)len;
      break;
    }
    }
    outp += (size_t)len;
  }
  if (outp != tsize || patch_crc32(dst, outp) != dst_crc) goto bad;
  *out = dst;
  *out_size = outp;
  return PATCH_OK;
bad:
  free(dst);
  return PATCH_BAD_FORMAT;
}

PatchStatus patch_apply(const uint8_t *patch, size_t patch_size, const uint8_t *src, size_t src_size,
                        size_t header_skip, uint8_t **out, size_t *out_size) {
  switch (patch_detect(patch, patch_size)) {
  case PATCH_FORMAT_IPS:
    return apply_ips(patch, patch_size, src, src_size, header_skip, out, out_size);
  case PATCH_FORMAT_BPS:
    return apply_bps(patch, patch_size, src, src_size, out, out_size);
  default:
    return PATCH_BAD_FORMAT;
  }
}

const char *patch_status_text(PatchStatus s) {
  switch (s) {
  case PATCH_OK: return "ok";
  case PATCH_BAD_FORMAT: return "patch inválido ou corrompido";
  case PATCH_WRONG_SOURCE: return "patch feito para outra versão da ROM";
  case PATCH_TOO_BIG: return "ROM resultante grande demais";
  case PATCH_NO_MEMORY: return "sem memória ou sem espaço para gravar";
  case PATCH_CANCELLED: return "cancelado";
  }
  return "?";
}

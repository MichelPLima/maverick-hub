/* Cx4: a tabela matemática por fórmula e um programa pequeno montado à mão
 * (nada aqui vem de uma ROM). */
#include <stdlib.h>

#include "cx4/cx4.h"
#include "util/sha256.h"

#include "../core/test_main.h"

/* Instruções usadas pelo programa de teste (16 bits, little-endian). */
#define LD_A_IMM(n) (0x6400 | (n))
#define LD_A_REG(r) (0x6000 | (r))
#define ST_REG_A(r) (0xE000 | (r))
#define ADD_IMM(n) (0x8400 | (n))
#define SUB_IMM(n) (0x9400 | (n)) /* A = A - n */
#define MUL_IMM(n) (0x9C00 | (n))
#define RDROM(n) (0x7400 | (n))
#define WRRAM(b, n) (0xEC00 | ((b) << 8) | (n))
#define JMP(n) (0x0800 | (n))
#define JZ(n) (0x0C00 | (n))
#define JSR(n) (0x2800 | (n))
#define RTS 0x3C00
#define HALT 0xFC00
#define REG_MUL_LOW 0x02
#define REG_ROM 0x08
#define REG_RAM 0x0C
#define REG_R(n) (0x60 + (n))

static uint8_t g_rom[0x10000];
static int g_irqs;

static void on_irq(void *user, bool on) {
  (void)user;
  if (on) g_irqs++;
}

static void put_program(uint32_t offset, const uint16_t *code, int n) {
  for (int i = 0; i < n; i++) {
    g_rom[offset + i * 2] = (uint8_t)code[i];
    g_rom[offset + i * 2 + 1] = (uint8_t)(code[i] >> 8);
  }
}

static uint32_t dram24(uint16_t adr, uint64_t now) {
  return (uint32_t)(cx4_read(adr, 0, now) | (cx4_read((uint16_t)(adr + 1), 0, now) << 8) |
                    (cx4_read((uint16_t)(adr + 2), 0, now) << 16));
}

static void test_table(void) {
  const uint32_t *t = cx4_data_rom();
  static uint8_t bytes[1024 * 3];
  for (int i = 0; i < 1024; i++) {
    bytes[i * 3] = (uint8_t)t[i];
    bytes[i * 3 + 1] = (uint8_t)(t[i] >> 8);
    bytes[i * 3 + 2] = (uint8_t)(t[i] >> 16);
  }
  Sha256 ctx;
  uint8_t digest[32];
  char hex[65];
  sha256_init(&ctx);
  sha256_update(&ctx, bytes, sizeof(bytes));
  sha256_final(&ctx, digest);
  for (int i = 0; i < 32; i++) snprintf(hex + i * 2, 3, "%02x", digest[i]);
  /* A tabela do chip (24 bits, little-endian). */
  CHECK_STR(hex, "ae8d4d1961b93421ff00b3caa1d0f0ce7783e749772a3369c36b3dbf0d37ef18");
}

static void test_program(void) {
  /* 7 * 6 + 1 em $6000; constante $101 da tabela em $6003; soma 5+4+3+2+1 num
   * laço, com sub-rotina, em $6006. */
  static const uint16_t code[] = {
      /* 00 */ LD_A_IMM(7), MUL_IMM(6), LD_A_REG(REG_MUL_LOW), ADD_IMM(1),
      /* 04 */ ST_REG_A(REG_RAM), WRRAM(0, 0), WRRAM(1, 1), WRRAM(2, 2),
      /* 08 */ RDROM(0x101), LD_A_REG(REG_ROM), ST_REG_A(REG_RAM), WRRAM(0, 3),
      /* 0C */ WRRAM(1, 4), WRRAM(2, 5), LD_A_IMM(0), ST_REG_A(REG_R(1)),
      /* 10 */ LD_A_IMM(5), ST_REG_A(REG_R(0)), JSR(0x20), LD_A_REG(REG_R(0)),
      /* 14 */ SUB_IMM(1), ST_REG_A(REG_R(0)), JZ(0x18), JMP(0x12),
      /* 18 */ LD_A_REG(REG_R(1)), ST_REG_A(REG_RAM), WRRAM(0, 6), WRRAM(1, 7),
      /* 1C */ WRRAM(2, 8), HALT, HALT, HALT,
      /* 20 */ LD_A_REG(REG_R(1)), 0x8000 | REG_R(0) /* ADD A, R0 */, ST_REG_A(REG_R(1)), RTS,
  };
  put_program(0x0200, code, (int)(sizeof(code) / sizeof(code[0])));
  cx4_init(g_rom, sizeof(g_rom), on_irq, NULL);
  uint64_t now = 1000;
  CHECK((cx4_read(0x7F5E, 0, now) & 0x40) == 0); /* parado */
  /* Base do programa: $00:8000 (página 1 = $00:8200). */
  cx4_write(0x7F49, 0x00, now);
  cx4_write(0x7F4A, 0x80, now);
  cx4_write(0x7F4B, 0x00, now);
  cx4_write(0x7F4D, 0x01, now);
  cx4_write(0x7F4E, 0x00, now);
  cx4_write(0x7F4F, 0x00, now);                  /* parte do endereço 0 */
  CHECK((cx4_read(0x7F5E, 0, now + 10) & 0x40) != 0); /* rodando */
  now += 100000;
  CHECK((cx4_read(0x7F5E, 0, now) & 0x40) == 0);
  CHECK((cx4_read(0x7F5E, 0, now) & 0x02) != 0); /* terminou: pediu IRQ */
  CHECK(g_irqs == 1);
  CHECK(dram24(0x6000, now) == 43);
  CHECK(dram24(0x6003, now) == 0x100000); /* raiz de 1, em ponto fixo */
  CHECK(dram24(0x6006, now) == 15);
}

static void test_polling(void) {
  /* Sem o relógio andar (código recompilado num laço de espera), as leituras
   * do estado fazem o chip terminar. */
  uint64_t now = 500;
  cx4_reset();
  cx4_sync(now);
  cx4_write(0x7F4A, 0x80, now);
  cx4_write(0x7F4D, 0x01, now);
  cx4_write(0x7F4F, 0x00, now);
  int reads = 0;
  while ((cx4_read(0x7F5E, 0, now) & 0x40) && reads < 10000) reads++;
  CHECK(reads > 0 && reads < 10000);
  CHECK(dram24(0x6006, now) == 15);
}

static void test_dma(void) {
  for (int i = 0; i < 64; i++) g_rom[0x1000 + i] = (uint8_t)(i * 3 + 1);
  uint64_t now = 500;
  cx4_reset();
  cx4_sync(now);
  /* ROM $00:9000 -> RAM do chip $00:6100, 64 bytes. */
  static const uint8_t regs[8] = {0x00, 0x90, 0x00, 64, 0, 0x00, 0x61, 0x00};
  for (int i = 0; i < 8; i++) cx4_write((uint16_t)(0x7F40 + i), regs[i], now);
  now += 5000;
  int wrong = 0;
  for (int i = 0; i < 64; i++) wrong += cx4_read((uint16_t)(0x6100 + i), 0, now) != (uint8_t)(i * 3 + 1);
  CHECK(wrong == 0);
}

int main(void) {
  test_table();
  test_program();
  test_polling();
  test_dma();
  return TEST_RESULT();
}

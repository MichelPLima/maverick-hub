/* O interpretador do PlayStation nos casos que os jogos quase não usam, e os
 * estados salvos por versões anteriores. */
#include <stddef.h>
#include <stdlib.h>

#include "psx.h"
#include "test_main.h"

#define AT 0x80010000u
enum { V0 = 2, V1 = 3, A0 = 4, RA = 31 };

static uint32_t addiu(int rt, int rs, int imm) { return 9u << 26 | (uint32_t)rs << 21 | (uint32_t)rt << 16 | (imm & 0xFFFF); }
static uint32_t bne(int rs, int rt, int off) { return 5u << 26 | (uint32_t)rs << 21 | (uint32_t)rt << 16 | (off & 0xFFFF); }
static uint32_t beq(int rs, int rt, int off) { return 4u << 26 | (uint32_t)rs << 21 | (uint32_t)rt << 16 | (off & 0xFFFF); }
static uint32_t jal(uint32_t to) { return 3u << 26 | (to >> 2 & 0x3FFFFFF); }

static Psx *s_p;

static void start(const uint32_t *code, int n) {
  psx_reset(s_p);
  for (int i = 0; i < 32; i++) s_p->r[i] = 0;
  for (int i = 0; i < 64; i++) psx_wr32(s_p, AT + (uint32_t)i * 4, i < n ? code[i] : 0, 0);
  s_p->pc = AT;
}

/* Um desvio no lugar da instrução de atraso de outro. */
static void test_branch_in_delay_slot(void) {
  const uint32_t code[] = {
      bne(V0, 0, 7),       /* 00: se v0, para 20 */
      beq(0, 0, 11),       /* 04: sem o de cima, para 34; com ele, 20 + 2C = 4C */
      addiu(A0, A0, 1),    /* 08 */
      0, 0, 0, 0, 0,
      addiu(V1, V1, 1),    /* 20 */
      addiu(V1, V1, 0x10), /* 24 */
  };
  start(code, 10);
  s_p->r[V0] = 1;
  psx_interp_block(s_p);
  CHECK(s_p->pc == AT + 0x4C && s_p->r[V1] == 1 && s_p->r[A0] == 0); /* só a primeira do destino roda */

  start(code, 10);
  psx_interp_block(s_p);
  CHECK(s_p->pc == AT + 0x34 && s_p->r[V1] == 0 && s_p->r[A0] == 1); /* um desvio comum */

  const uint32_t call[] = {beq(0, 0, 7), jal(AT + 0x40), 0, 0, 0, 0, 0, 0, addiu(V1, V1, 1)};
  start(call, 9);
  psx_interp_block(s_p);
  CHECK(s_p->pc == AT + 0x40 && s_p->r[RA] == AT + 0x24 && s_p->r[V1] == 1);

  /* O segundo não vai: segue depois da que rodou. */
  const uint32_t stay[] = {beq(0, 0, 7), bne(0, 0, 3), 0, 0, 0, 0, 0, 0, addiu(V1, V1, 1)};
  start(stay, 9);
  psx_interp_block(s_p);
  CHECK(s_p->pc == AT + 0x24 && s_p->r[V1] == 1);
}

/* Um estado da versão 2 tem este tamanho, o dos arquivos que já existem. */
#define V2_BYTES 3882484u

static void test_old_state(void) {
  uint8_t *old = (uint8_t *)malloc(V2_BYTES);
  CHECK(old != NULL);
  if (!old) return;
  for (size_t i = 0; i < V2_BYTES; i++) old[i] = (uint8_t)(i * 7 + i / 251);
  const size_t head = offsetof(Psx, ev_time) + PSX_EV_SIO * sizeof(uint64_t); /* daqui em diante anda 8 bytes */
  CHECK(!psx_state_import(s_p, 1, old, V2_BYTES));
  CHECK(!psx_state_import(s_p, 2, old, V2_BYTES - 8));
  CHECK(!psx_state_import(s_p, PSX_STATE_VERSION, old, V2_BYTES));
  CHECK(psx_state_import(s_p, 2, old, V2_BYTES));
  CHECK(memcmp(s_p, old, head) == 0);
  CHECK(s_p->ev_time[PSX_EV_SIO] == UINT64_MAX);
  CHECK(memcmp(&s_p->frame_start, old + head, V2_BYTES - head) == 0);
  free(old);
}

int main(void) {
  s_p = (Psx *)calloc(1, sizeof(Psx));
  if (!s_p) return 1;
  test_branch_in_delay_slot();
  test_old_state();
  free(s_p);
  return TEST_RESULT();
}

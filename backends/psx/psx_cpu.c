/*
 * R3000A: interpretador de um bloco por vez e coprocessador 0.
 *
 * Um bloco vai do pc até a instrução de atraso do primeiro desvio (ou até um
 * syscall/break). O C gerado segue as mesmas regras, para dar o mesmo estado:
 *   - a carga só aparece depois da instrução seguinte (atraso de carga), mas
 *     nunca passa do fim do bloco;
 *   - os ciclos vêm de psx_op_cycles;
 *   - o relógio dos aparelhos só anda entre blocos.
 */
#include "psx.h"

/* 1 ciclo por instrução, mais a espera da RAM nas cargas, a conta da
 * multiplicação e da divisão e os comandos do GTE. O cache de instruções não
 * é simulado. */
uint32_t psx_op_cycles(uint32_t op) {
  static const uint8_t gte[64] = {
      [0x01] = 15, [0x06] = 8,  [0x0C] = 6,  [0x10] = 8,  [0x11] = 8,  [0x12] = 8,  [0x13] = 19, [0x14] = 13,
      [0x16] = 44, [0x1B] = 17, [0x1C] = 11, [0x1E] = 14, [0x20] = 30, [0x28] = 5,  [0x29] = 8,  [0x2A] = 17,
      [0x2D] = 5,  [0x2E] = 6,  [0x30] = 23, [0x3D] = 5,  [0x3E] = 5,  [0x3F] = 39,
  };
  uint32_t code = op >> 26;
  if (code >= 0x20 && code <= 0x26) return 4;
  if (code == 0x32) return 4;
  if (code == 0) {
    uint32_t fn = op & 63;
    if (fn == 0x18 || fn == 0x19) return 7;
    if (fn == 0x1A || fn == 0x1B) return 36;
  }
  if (code == 0x12 && (op & (1u << 25))) return gte[op & 63] ? gte[op & 63] : 1;
  return 1;
}

uint32_t psx_cop0_read(Psx *p, uint32_t n) {
  switch (n) {
    case 8: return p->badvaddr;
    case 12: return p->sr;
    case 13: return (p->cause & ~0x400u) | ((p->istat & p->imask) ? 0x400u : 0);
    case 14: return p->epc;
    case 15: return 2;
    default: return 0;
  }
}

void psx_cop0_write(Psx *p, uint32_t n, uint32_t v) {
  if (n == 12) {
    p->sr = v;
    p->next_event = 0; /* a interrupção pode ter sido liberada */
  } else if (n == 13) {
    p->cause = (p->cause & ~0x300u) | (v & 0x300u);
  } else if (n == 14) {
    p->epc = v;
  }
}

void psx_cop0_rfe(Psx *p) {
  p->sr = (p->sr & ~0xFu) | ((p->sr >> 2) & 0xFu);
  p->next_event = 0;
}

void psx_syscall(Psx *p, uint32_t pc) {
  switch (p->r[4]) {
    case 1: /* EnterCriticalSection */
      p->r[2] = (p->sr & 0x401u) == 0x401u;
      p->sr &= ~0x401u;
      break;
    case 2: /* ExitCriticalSection */
      p->sr |= 0x401u;
      p->next_event = 0;
      break;
    default:
      if (p->r[4]) psx_log(p, "syscall %u em %08X ignorado", p->r[4], pc);
      break;
  }
}

void psx_break(Psx *p, uint32_t pc) { psx_log(p, "break em %08X (ra %08X)", pc, p->r[31]); }

void psx_illegal(Psx *p, uint32_t pc, uint32_t op) {
  psx_log(p, "instrucao invalida %08X em %08X (ra %08X)", op, pc, p->r[31]);
}

typedef struct Load {
  uint32_t reg, val;
} Load;

/* Executa uma instrução que não é desvio. ld entra com a carga pendente da
 * anterior e sai com a desta. */
static void step(Psx *p, uint32_t pc, uint32_t op, Load *ld) {
  uint32_t *r = p->r;
  const uint32_t rs = (op >> 21) & 31, rt = (op >> 16) & 31, rd = (op >> 11) & 31, sh = (op >> 6) & 31;
  const uint32_t imm = op & 0xFFFFu, simm = (uint32_t)(int32_t)(int16_t)op;
  Load old = *ld;
  uint32_t dst = 0, val = 0; /* escrita comum */
  ld->reg = 0;
#define SET(n, v) (dst = (n), val = (v))
#define LOAD(n, v) (ld->reg = (n), ld->val = (v))
  switch (op >> 26) {
    case 0x00:
      switch (op & 63) {
        case 0x00: SET(rd, r[rt] << sh); break;
        case 0x02: SET(rd, r[rt] >> sh); break;
        case 0x03: SET(rd, (uint32_t)((int32_t)r[rt] >> sh)); break;
        case 0x04: SET(rd, r[rt] << (r[rs] & 31)); break;
        case 0x06: SET(rd, r[rt] >> (r[rs] & 31)); break;
        case 0x07: SET(rd, (uint32_t)((int32_t)r[rt] >> (r[rs] & 31))); break;
        case 0x10: SET(rd, p->hi); break;
        case 0x11: p->hi = r[rs]; break;
        case 0x12: SET(rd, p->lo); break;
        case 0x13: p->lo = r[rs]; break;
        case 0x18: psx_mult(p, r[rs], r[rt]); break;
        case 0x19: psx_multu(p, r[rs], r[rt]); break;
        case 0x1A: psx_div(p, r[rs], r[rt]); break;
        case 0x1B: psx_divu(p, r[rs], r[rt]); break;
        case 0x20: /* add: o estouro não gera exceção aqui */
        case 0x21: SET(rd, r[rs] + r[rt]); break;
        case 0x22:
        case 0x23: SET(rd, r[rs] - r[rt]); break;
        case 0x24: SET(rd, r[rs] & r[rt]); break;
        case 0x25: SET(rd, r[rs] | r[rt]); break;
        case 0x26: SET(rd, r[rs] ^ r[rt]); break;
        case 0x27: SET(rd, ~(r[rs] | r[rt])); break;
        case 0x2A: SET(rd, (int32_t)r[rs] < (int32_t)r[rt]); break;
        case 0x2B: SET(rd, r[rs] < r[rt]); break;
        default: psx_illegal(p, pc, op); break;
      }
      break;
    case 0x08:
    case 0x09: SET(rt, r[rs] + simm); break;
    case 0x0A: SET(rt, (int32_t)r[rs] < (int32_t)simm); break;
    case 0x0B: SET(rt, r[rs] < simm); break;
    case 0x0C: SET(rt, r[rs] & imm); break;
    case 0x0D: SET(rt, r[rs] | imm); break;
    case 0x0E: SET(rt, r[rs] ^ imm); break;
    case 0x0F: SET(rt, imm << 16); break;
    case 0x10:
      if (rs == 0) LOAD(rt, psx_cop0_read(p, rd));
      else if (rs == 4) psx_cop0_write(p, rd, r[rt]);
      else if (rs == 16 && (op & 63) == 0x10) psx_cop0_rfe(p);
      else psx_illegal(p, pc, op);
      break;
    case 0x12:
      if (op & (1u << 25)) psx_gte_command(p, op);
      else if (rs == 0) LOAD(rt, psx_gte_read_data(p, rd));
      else if (rs == 2) LOAD(rt, psx_gte_read_ctrl(p, rd));
      else if (rs == 4) psx_gte_write_data(p, rd, r[rt]);
      else if (rs == 6) psx_gte_write_ctrl(p, rd, r[rt]);
      else psx_illegal(p, pc, op);
      break;
    case 0x20: LOAD(rt, (uint32_t)(int32_t)(int8_t)psx_rd8(p, r[rs] + simm, 0)); break;
    case 0x21: LOAD(rt, (uint32_t)(int32_t)(int16_t)psx_rd16(p, r[rs] + simm, 0)); break;
    /* lwl e lwr juntam com a carga pendente do mesmo registrador. */
    case 0x22: LOAD(rt, psx_lwl(p, r[rs] + simm, old.reg == rt ? old.val : r[rt], 0)); break;
    case 0x23: LOAD(rt, psx_rd32(p, r[rs] + simm, 0)); break;
    case 0x24: LOAD(rt, psx_rd8(p, r[rs] + simm, 0)); break;
    case 0x25: LOAD(rt, psx_rd16(p, r[rs] + simm, 0)); break;
    case 0x26: LOAD(rt, psx_lwr(p, r[rs] + simm, old.reg == rt ? old.val : r[rt], 0)); break;
    case 0x28: psx_wr8(p, r[rs] + simm, r[rt], 0); break;
    case 0x29: psx_wr16(p, r[rs] + simm, r[rt], 0); break;
    case 0x2A: psx_swl(p, r[rs] + simm, r[rt], 0); break;
    case 0x2B: psx_wr32(p, r[rs] + simm, r[rt], 0); break;
    case 0x2E: psx_swr(p, r[rs] + simm, r[rt], 0); break;
    case 0x32: psx_gte_write_data(p, rt, psx_rd32(p, r[rs] + simm, 0)); break;
    case 0x3A: psx_wr32(p, r[rs] + simm, psx_gte_read_data(p, rt), 0); break;
    default: psx_illegal(p, pc, op); break;
  }
#undef SET
#undef LOAD
  /* A carga anterior chega agora; a escrita desta instrução (ou outra carga
   * no mesmo registrador) vale mais. */
  if (old.reg && old.reg != ld->reg) r[old.reg] = old.val;
  if (dst) r[dst] = val;
}

/* Um desvio: para onde, se vai, e o registrador do endereço de volta (0:
 * nenhum). from: o endereço da instrução de atraso, de onde os alvos relativos
 * contam. false: op não é um desvio. */
static bool branch(const Psx *p, uint32_t op, uint32_t from, uint32_t *target, bool *taken, uint32_t *link) {
  const uint32_t *r = p->r;
  const uint32_t code = op >> 26, fn = op & 63, rs = (op >> 21) & 31, rt = (op >> 16) & 31;
  *link = 0;
  if (code == 0 && (fn == 0x08 || fn == 0x09)) {
    *taken = true;
    *target = r[rs];
    if (fn == 0x09) *link = (op >> 11) & 31;
    return true;
  }
  if (code == 2 || code == 3) {
    *taken = true;
    *target = (from & 0xF0000000u) | ((op & 0x3FFFFFFu) << 2);
    if (code == 3) *link = 31;
    return true;
  }
  if (code != 1 && (code < 4 || code > 7)) return false;
  *target = from + ((uint32_t)(int32_t)(int16_t)op << 2);
  if (code == 1) {
    *taken = (rt & 1) ? (int32_t)r[rs] >= 0 : (int32_t)r[rs] < 0;
    if ((rt & 0x1E) == 0x10) *link = 31;
  } else if (code == 4) *taken = r[rs] == r[rt];
  else if (code == 5) *taken = r[rs] != r[rt];
  else if (code == 6) *taken = (int32_t)r[rs] <= 0;
  else *taken = (int32_t)r[rs] > 0;
  return true;
}

void psx_interp_block(Psx *p) {
  uint32_t *r = p->r;
  uint32_t pc = p->pc;
  Load ld = {0, 0};
  p->host.interp_blocks++;
  if (p->host.coverage && (pc & 0x1FFFFFFFu) < PSX_RAM_SIZE) p->host.coverage[(pc & 0x1FFFFFu) >> 2] = 1;
  for (;;) {
    uint32_t op = psx_rd32(p, pc, 0), target, link;
    bool taken;
    p->cycles += psx_op_cycles(op);
    if (op >> 26 == 0 && ((op & 63) == 0x0C || (op & 63) == 0x0D)) {
      if (ld.reg) r[ld.reg] = ld.val;
      p->pc = pc + 4;
      if ((op & 63) == 0x0C) psx_syscall(p, pc);
      else psx_break(p, pc);
      return;
    }
    if (!branch(p, op, pc + 4, &target, &taken, &link)) {
      step(p, pc, op, &ld);
      pc += 4;
      continue;
    }
    /* Desvio: a carga pendente chega, o endereço de volta é gravado e a
     * instrução de atraso roda antes do salto. */
    if (ld.reg) r[ld.reg] = ld.val;
    ld.reg = 0;
    if (link) r[link] = pc + 8;
    uint32_t slot = pc + 4, next = taken ? target : pc + 8;
    op = psx_rd32(p, slot, 0);
    p->cycles += psx_op_cycles(op);
    if (branch(p, op, next, &target, &taken, &link)) {
      /* Um desvio no lugar da instrução de atraso: a de atraso dele é a
       * primeira do destino do anterior. */
      if (link) r[link] = next + 4;
      slot = next;
      next = taken ? target : next + 4;
      op = psx_rd32(p, slot, 0);
      p->cycles += psx_op_cycles(op);
    }
    step(p, slot, op, &ld);
    if (ld.reg) r[ld.reg] = ld.val;
    p->pc = next;
    return;
  }
}

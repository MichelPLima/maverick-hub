/*
 * Cx4 (Hitachi HG51B S169): ver cx4.h.
 *
 * Portado para C do ares (component/processor/hg51b e
 * sfc/coprocessor/hitachidsp), Copyright (c) 2004-2025 ares team, Near et al,
 * licença ISC (LICENSE-ares.txt). Mudanças: execução em atraso com contagem
 * de ciclos, decodificação por switch, tabela matemática por fórmula.
 */
#include "cx4.h"

#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "statehandler.h" /* LakeSnes */

#define CX4_HZ 20000000ull
#define MASTER_HZ 21477272ull

#define M24 0xFFFFFFu
#define SIGN 0x800000u

typedef struct Cx4 {
  /* Memórias. */
  uint16_t program[2][256]; /* cache de instruções: duas páginas */
  uint8_t dram[0xC00];
  /* Registradores. */
  uint16_t pb; /* 15 bits */
  uint8_t pc;
  uint8_t n, z, c, v, i;
  uint32_t a, mdr, rom, ram, mar, dpr;
  uint16_t p; /* 15 bits */
  uint64_t mul; /* 48 bits */
  uint32_t gpr[16];
  uint32_t stack[8];
  /* Controle. */
  uint8_t lock, halt, irq, two_roms;
  uint8_t vector[32];
  uint8_t wait_rom, wait_ram;
  uint8_t suspend;
  uint8_t suspend_len;
  uint8_t cache_enable, cache_page, cache_preload, cache_lock[2];
  uint32_t cache_addr[2], cache_base;
  uint16_t cache_pb;
  uint8_t cache_pc;
  uint8_t dma_enable;
  uint32_t dma_source, dma_target;
  uint16_t dma_length;
  uint8_t bus_enable, bus_reading, bus_writing, bus_pending;
  uint32_t bus_addr;
  /* Tempo. */
  uint64_t last; /* instante da última sincronia, em ciclos mestre */
  uint64_t frac; /* resto da conversão mestre -> Cx4 */
  int64_t budget; /* ciclos do Cx4 a gastar; negativo: já gastos adiantados */
  uint8_t transfer; /* os ciclos adiantados são de DMA ou de carga (barramento ocupado) */
} Cx4;

static Cx4 s;
static const uint8_t *s_rom;
static uint32_t s_rom_mask;
static void (*s_irq)(void *, bool);
static void *s_irq_user;
static uint32_t s_data_rom[1024];
static bool s_data_ready;
static uint64_t s_instructions;

/* Ganchos das melhorias (cx4_hooks_add). s_hook_at: há gancho nesse pc. */
#define MAX_HOOKS 16
static struct {
  uint32_t page;
  uint8_t pc;
  Cx4HookFn fn;
  void *user;
} s_hooks[MAX_HOOKS];
static int s_hook_count;
static uint8_t s_hook_at[256];

/* --- tabela matemática ----------------------------------------------------- */

static uint32_t table_value(double x) {
  x = floor(x + 1e-6);
  return x > 16777215.0 ? M24 : (uint32_t)x;
}

const uint32_t *cx4_data_rom(void) {
  if (s_data_ready) return s_data_rom;
  const double half_pi = 1.57079632679489661923;
  for (int i = 0; i < 256; i++) {
    s_data_rom[i] = i ? 0x800000u / (uint32_t)i : M24;
    s_data_rom[0x100 + i] = table_value(1048576.0 * sqrt((double)i));
  }
  for (int i = 0; i < 128; i++) {
    double angle = half_pi * i / 128.0;
    s_data_rom[0x200 + i] = table_value(16777216.0 * sin(angle));
    s_data_rom[0x280 + i] = table_value(8388608.0 / half_pi * asin(i / 128.0));
    s_data_rom[0x300 + i] = table_value(65536.0 * tan(angle));
    s_data_rom[0x380 + i] = table_value(16777216.0 * cos(angle));
  }
  s_data_ready = true;
  return s_data_rom;
}

/* --- barramento do chip ---------------------------------------------------- */

static bool is_rom(uint32_t a) { return (a & 0x408000) == 0x008000 || (a & 0xC00000) == 0xC00000; }
static bool is_ram(uint32_t a) { return (a & 0xF88000) == 0x700000; }
static bool is_dram(uint32_t a) { return (a & 0x40E000) == 0x006000 && (a & 0x0C00) != 0x0C00; }
static bool is_io(uint32_t a) { return (a & 0x40EC00) == 0x006C00; }

static uint8_t io_read(uint32_t adr);
static void io_write(uint32_t adr, uint8_t val);

static uint8_t chip_read(uint32_t a) {
  a &= M24;
  if (is_rom(a)) return s_rom[(((a & 0x3F0000) >> 1) | (a & 0x7FFF)) & s_rom_mask];
  if (is_ram(a)) return 0x00; /* X2 e X3 não têm RAM no cartucho */
  if (is_dram(a)) return s.dram[a & 0xFFF];
  if (is_io(a)) return io_read(a);
  return 0x00;
}

static void chip_write(uint32_t a, uint8_t v) {
  a &= M24;
  if (is_rom(a) || is_ram(a)) return;
  if (is_dram(a)) s.dram[a & 0xFFF] = v;
  else if (is_io(a)) io_write(a, v);
}

static int wait_of(uint32_t a) {
  if (is_rom(a & M24)) return 1 + s.wait_rom;
  if (is_ram(a & M24)) return 1 + s.wait_ram;
  return 0;
}

/* Gasta ciclos e completa o acesso pendente ao barramento (RDBUS/WRBUS). */
static void spend(int clocks) {
  s.budget -= clocks;
  if (!s.bus_enable) return;
  if (s.bus_pending > clocks) {
    s.bus_pending = (uint8_t)(s.bus_pending - clocks);
    return;
  }
  s.bus_enable = 0;
  s.bus_pending = 0;
  if (s.bus_reading) {
    s.bus_reading = 0;
    s.mdr = chip_read(s.bus_addr);
  }
  if (s.bus_writing) {
    s.bus_writing = 0;
    chip_write(s.bus_addr, (uint8_t)s.mdr);
  }
}

static void stop(void) {
  s.halt = 1;
  if (!s.irq) {
    s.i = 1;
    if (s_irq) s_irq(s_irq_user, true);
  }
}

/* --- cache de programa e DMA ----------------------------------------------- */

/* Deixa a página pb do programa na cache. false: as duas estão travadas. */
static bool cache_fill(void) {
  uint32_t addr = (s.cache_base + s.pb * 512u) & M24;
  if (!s.cache_preload) {
    if (s.cache_addr[s.cache_page] == addr) return s.cache_enable = 0, true;
    s.cache_page ^= 1;
    if (s.cache_addr[s.cache_page] == addr) return s.cache_enable = 0, true;
    if (s.cache_lock[s.cache_page]) s.cache_page ^= 1;
    if (s.cache_lock[s.cache_page]) return s.cache_enable = 0, false;
  }
  s.cache_preload = 0;
  s.cache_addr[s.cache_page] = addr;
  uint16_t *page = s.program[s.cache_page];
  for (int i = 0; i < 256; i++) {
    spend(wait_of(addr));
    uint8_t lo = chip_read(addr++);
    spend(wait_of(addr));
    page[i] = (uint16_t)(lo | (chip_read(addr++) << 8));
  }
  s.transfer = 1;
  s.cache_enable = 0;
  return true;
}

static void dma_run(void) {
  for (uint32_t i = 0; i < s.dma_length; i++) {
    uint32_t source = (s.dma_source + i) & M24, target = (s.dma_target + i) & M24;
    if ((is_rom(source) && is_rom(target)) || (is_ram(source) && is_ram(target))) {
      s.lock = 1;
      return;
    }
    spend(wait_of(source));
    uint8_t v = chip_read(source);
    spend(wait_of(target));
    chip_write(target, v);
  }
  s.transfer = 1;
  s.dma_enable = 0;
}

/* --- registradores --------------------------------------------------------- */

static const uint32_t k_constants[16] = {
    0x000000, 0xFFFFFF, 0x00FF00, 0xFF0000, 0x00FFFF, 0xFFFF00, 0x800000, 0x7FFFFF,
    0x008000, 0x007FFF, 0xFF7FFF, 0xFFFF7F, 0x010000, 0xFEFFFF, 0x000100, 0x00FEFF,
};

static void bus_request(bool write, uint8_t pending) {
  s.bus_enable = 1;
  if (write) s.bus_writing = 1;
  else s.bus_reading = 1;
  s.bus_pending = pending;
  s.bus_addr = s.mar;
}

static uint32_t reg_read(unsigned r) {
  r &= 0x7F;
  if (r >= 0x60) return s.gpr[r & 0xF];
  if (r >= 0x50) return k_constants[r & 0xF];
  switch (r) {
  case 0x01: return (uint32_t)(s.mul >> 24) & M24;
  case 0x02: return (uint32_t)s.mul & M24;
  case 0x03: return s.mdr;
  case 0x08: return s.rom;
  case 0x0C: return s.ram;
  case 0x13: return s.mar;
  case 0x1C: return s.dpr;
  case 0x20: return s.pc;
  case 0x28: return s.p;
  case 0x2E: bus_request(false, s.wait_rom); return 0;
  case 0x2F: bus_request(false, s.wait_ram); return 0;
  default: return 0;
  }
}

static void reg_write(unsigned r, uint32_t v) {
  r &= 0x7F;
  v &= M24;
  if (r >= 0x60) {
    s.gpr[r & 0xF] = v;
    return;
  }
  switch (r) {
  case 0x01: s.mul = (s.mul & 0xFFFFFFull) | ((uint64_t)v << 24); break;
  case 0x02: s.mul = (s.mul & 0xFFFFFF000000ull) | v; break;
  case 0x03: s.mdr = v; break;
  case 0x08: s.rom = v; break;
  case 0x0C: s.ram = v; break;
  case 0x13: s.mar = v; break;
  case 0x1C: s.dpr = v; break;
  case 0x20: s.pc = (uint8_t)v; break;
  case 0x28: s.p = (uint16_t)(v & 0x7FFF); break;
  case 0x2E: bus_request(true, s.wait_rom); break;
  case 0x2F: bus_request(true, s.wait_ram); break;
  default: break;
  }
}

/* --- instruções ------------------------------------------------------------ */

static uint32_t set_nz(uint32_t v) {
  v &= M24;
  s.n = (v & SIGN) != 0;
  s.z = v == 0;
  return v;
}

static uint32_t op_add(uint32_t x, uint32_t y) {
  uint32_t z = x + y;
  s.c = z > M24;
  s.v = (~(x ^ y) & (x ^ z) & SIGN) != 0;
  return set_nz(z);
}

static uint32_t op_sub(uint32_t x, uint32_t y) {
  int32_t z = (int32_t)x - (int32_t)y;
  s.c = z >= 0;
  s.v = (~(x ^ y) & (x ^ (uint32_t)z) & SIGN) != 0;
  return set_nz((uint32_t)z);
}

static int64_t sx24(uint32_t v) { return (int64_t)(int32_t)((v & M24) << 8) >> 8; }

static void op_mul(uint32_t y) { s.mul = (uint64_t)(sx24(s.a) * sx24(y)) & 0xFFFFFFFFFFFFull; }

static unsigned shift_count(uint32_t n) {
  n &= 31;
  return n > 24 ? 0 : n;
}

/* type: 0 SHR, 1 ASR, 2 ROR, 3 SHL. */
static uint32_t op_shift(int type, uint32_t n) {
  unsigned k = shift_count(n);
  switch (type) {
  case 0: return set_nz(s.a >> k);
  case 1: return set_nz((uint32_t)(sx24(s.a) >> k));
  case 2: return set_nz((s.a >> k) | (s.a << (24 - k)));
  default: return set_nz(s.a << k);
  }
}

static void push(void) {
  memmove(&s.stack[1], &s.stack[0], 7 * sizeof(s.stack[0]));
  s.stack[0] = ((uint32_t)s.pb << 8) | s.pc;
}

static void pull(void) {
  uint32_t v = s.stack[0];
  memmove(&s.stack[0], &s.stack[1], 7 * sizeof(s.stack[0]));
  s.stack[7] = 0;
  s.pb = (uint16_t)((v >> 8) & 0x7FFF);
  s.pc = (uint8_t)v;
}

static unsigned dram_index(uint32_t a) {
  a &= 0xFFF;
  return a >= 0xC00 ? a - 0x400 : a;
}

static void op_rdram(int byte, uint32_t a) {
  int sh = byte * 8;
  s.ram = (s.ram & ~(0xFFu << sh)) | ((uint32_t)s.dram[dram_index(a)] << sh);
}

static void op_wrram(int byte, uint32_t a) { s.dram[dram_index(a)] = (uint8_t)(s.ram >> (byte * 8)); }

/* Próxima instrução; no fim da página 0, segue na página 1 com o banco P. */
static void advance(void) {
  if (++s.pc) return;
  if (s.cache_page == 1) {
    stop();
    return;
  }
  s.cache_page = 1;
  if (s.cache_lock[1]) {
    stop();
    return;
  }
  s.pb = s.p;
  if (!cache_fill()) stop();
}

/* JMP e JSR: bits 10-12 escolhem a condição (0 sempre, 1 Z, 2 C, 3 N, 4 V). */
static bool condition(int k) {
  switch (k) {
  case 0: return true;
  case 1: return s.z;
  case 2: return s.c;
  case 3: return s.n;
  default: return s.v;
  }
}

static bool run_hooks(uint32_t page) {
  uint8_t pc = s.pc;
  for (int i = 0; i < s_hook_count; i++)
    if (s_hooks[i].pc == pc && s_hooks[i].page == page && s_hooks[i].fn(s_hooks[i].user)) return true;
  return false;
}

static void execute(void) {
  uint32_t addr = (s.cache_base + s.pb * 512u) & M24;
  if ((s.cache_addr[s.cache_page] != addr || s.cache_preload) && !cache_fill()) {
    stop();
    return;
  }
  if (s_hook_at[s.pc] && run_hooks(addr)) {
    spend(1);
    return;
  }
  uint16_t op = s.program[s.cache_page][s.pc];
  advance();
  spend(1);
  s_instructions++;

  static const uint8_t k_shift[4] = {0, 1, 8, 16};
  uint32_t imm = op & 0xFF;
  unsigned g = op >> 10; /* 6 bits de cima */

  if (g >= 0x12 && g <= 0x15) { /* CMPR e CMP (só flags) */
    uint32_t x = (s.a << k_shift[(op >> 8) & 3]) & M24;
    uint32_t y = (g & 1) ? imm : reg_read(op & 0x7F);
    if (g < 0x14) op_sub(y, x);
    else op_sub(x, y);
    return;
  }
  if (g >= 0x20 && g <= 0x2F && g != 0x26 && g != 0x27) { /* conta com A deslocado */
    uint32_t x = (s.a << k_shift[(op >> 8) & 3]) & M24;
    uint32_t y = (g & 1) ? imm : reg_read(op & 0x7F);
    switch (g >> 1) {
    case 0x10: s.a = op_add(x, y); break;
    case 0x11: s.a = op_sub(y, x); break;
    case 0x12: s.a = op_sub(x, y); break;
    case 0x14: s.a = set_nz(~x ^ y); break;
    case 0x15: s.a = set_nz(x ^ y); break;
    case 0x16: s.a = set_nz(x & y); break;
    case 0x17: s.a = set_nz(x | y); break;
    default: break;
    }
    return;
  }
  if (g >= 0x30 && g <= 0x37) { /* SHR, ASR, ROR, SHL */
    s.a = op_shift((g - 0x30) >> 1, (g & 1) ? (uint32_t)(op & 31) : reg_read(op & 0x7F));
    return;
  }

  switch (g) {
  case 0x02: case 0x03: case 0x04: case 0x05: case 0x06: /* JMP */
    if (!condition((int)g - 0x02)) return;
    if (op & 0x200) s.pb = s.p;
    s.pc = (uint8_t)imm;
    spend(2);
    return;
  case 0x07: /* WAIT */
    if (s.bus_enable) spend(s.bus_pending);
    return;
  case 0x09: { /* SKIP: bits 8-9 V, C, Z, N; bit 0 o valor que pula */
    int k = (op >> 8) & 3;
    uint8_t flag = k == 0 ? s.v : k == 1 ? s.c : k == 2 ? s.z : s.n;
    if (flag != (op & 1)) return;
    advance();
    spend(1);
    return;
  }
  case 0x0A: case 0x0B: case 0x0C: case 0x0D: case 0x0E: /* JSR */
    if (!condition((int)g - 0x0A)) return;
    push();
    if (op & 0x200) s.pb = s.p;
    s.pc = (uint8_t)imm;
    spend(2);
    return;
  case 0x0F: /* RTS */
    pull();
    spend(2);
    return;
  case 0x10: s.mar = (s.mar + 1) & M24; return; /* INC MAR */
  case 0x16:
    if (((op >> 8) & 3) == 1) s.a = set_nz((uint32_t)(int32_t)(int8_t)s.a); /* SXB */
    else if (((op >> 8) & 3) == 2) s.a = set_nz((uint32_t)(int32_t)(int16_t)s.a); /* SXW */
    return;
  case 0x18: /* LD com registrador */
    switch ((op >> 8) & 3) {
    case 0: s.a = reg_read(op & 0x7F); return;
    case 1: s.mdr = reg_read(op & 0x7F); return;
    case 2: s.mar = reg_read(op & 0x7F); return;
    default: s.p = (uint16_t)(s.gpr[op & 0xF] & 0x7FFF); return;
    }
  case 0x19: /* LD com imediato */
    switch ((op >> 8) & 3) {
    case 0: s.a = imm; return;
    case 1: s.mdr = imm; return;
    case 2: s.mar = imm; return;
    default: s.p = (uint16_t)imm; return;
    }
  case 0x1A: if (((op >> 8) & 3) != 3) op_rdram((op >> 8) & 3, s.a); return;
  case 0x1B: if (((op >> 8) & 3) != 3) op_rdram((op >> 8) & 3, s.dpr + imm); return;
  case 0x1C: s.rom = s_data_rom[s.a & 0x3FF]; return;
  case 0x1D: s.rom = s_data_rom[op & 0x3FF]; return;
  case 0x1F: /* LD PL / LD PH */
    if (((op >> 8) & 3) == 0) s.p = (uint16_t)((s.p & 0x7F00) | imm);
    else if (((op >> 8) & 3) == 1) s.p = (uint16_t)((s.p & 0x00FF) | ((imm & 0x7F) << 8));
    return;
  case 0x26: op_mul(reg_read(op & 0x7F)); return;
  case 0x27: op_mul(imm); return;
  case 0x38: /* ST */
    if (((op >> 8) & 3) == 0) reg_write(op & 0x7F, s.a);
    else if (((op >> 8) & 3) == 1) reg_write(op & 0x7F, s.mdr);
    return;
  case 0x3A: if (((op >> 8) & 3) != 3) op_wrram((op >> 8) & 3, s.a); return;
  case 0x3B: if (((op >> 8) & 3) != 3) op_wrram((op >> 8) & 3, s.dpr + imm); return;
  case 0x3C: { /* SWAP */
    uint32_t t = s.a;
    s.a = s.gpr[op & 0xF];
    s.gpr[op & 0xF] = t;
    return;
  }
  case 0x3E: s.a = s.ram = s.dpr = 0; s.p = 0; return; /* CLEAR */
  case 0x3F: stop(); return; /* HALT */
  default: return; /* 00, 01, 08, 11, 17, 1E, 39, 3D: NOP */
  }
}

/* --- tempo ----------------------------------------------------------------- */

static bool idle(void) {
  return s.lock || (s.halt && !s.cache_enable && !s.dma_enable && !s.suspend);
}

static void run(void) {
  while (s.budget > 0) {
    s.transfer = 0; /* os ciclos adiantados do DMA já passaram */
    if (s.lock) {
      s.budget = 0;
    } else if (s.suspend) {
      if (!s.suspend_len) {
        s.budget = 0; /* até a CPU mandar continuar */
      } else {
        spend(s.suspend_len);
        s.suspend_len = 0;
        s.suspend = 0;
      }
    } else if (s.cache_enable) {
      cache_fill();
    } else if (s.dma_enable) {
      dma_run();
    } else if (s.halt) {
      if (s.bus_enable) spend(1);
      else s.budget = 0;
    } else {
      execute();
    }
  }
}

void cx4_sync(uint64_t now) {
  uint64_t delta = now - s.last;
  s.last = now;
  if (delta > MASTER_HZ) delta = 0; /* relógio trocado (reset, save state) */
  if (idle() && s.budget >= 0 && !s.bus_enable) { /* parado: nada a rodar */
    s.budget = 0;
    s.frac = 0;
    s.transfer = 0;
    return;
  }
  uint64_t t = delta * CX4_HZ + s.frac;
  s.budget += (int64_t)(t / MASTER_HZ);
  s.frac = t % MASTER_HZ;
  run();
}

static bool transferring(void) { return s.transfer && s.budget < 0; }
static bool chip_busy(void) { return s.cache_enable || s.dma_enable || s.bus_pending || transferring(); }

/* --- registradores vistos pela CPU ($7C00-$7FFF) --------------------------- */

static uint8_t byte_of(uint32_t v, int n) { return (uint8_t)(v >> (n * 8)); }
static void put_byte(uint32_t *v, int n, uint8_t b) { *v = (*v & ~(0xFFu << (n * 8))) | ((uint32_t)b << (n * 8)); }

static uint8_t io_read(uint32_t adr) {
  unsigned r = 0x7C00 | (adr & 0x3FF);
  switch (r) {
  case 0x7F40: case 0x7F41: case 0x7F42: return byte_of(s.dma_source, (int)(r - 0x7F40));
  case 0x7F43: case 0x7F44: return byte_of(s.dma_length, (int)(r - 0x7F43));
  case 0x7F45: case 0x7F46: case 0x7F47: return byte_of(s.dma_target, (int)(r - 0x7F45));
  case 0x7F48: return s.cache_page;
  case 0x7F49: case 0x7F4A: case 0x7F4B: return byte_of(s.cache_base, (int)(r - 0x7F49));
  case 0x7F4C: return (uint8_t)(s.cache_lock[0] | (s.cache_lock[1] << 1));
  case 0x7F4D: return (uint8_t)s.cache_pb;
  case 0x7F4E: return (uint8_t)(s.cache_pb >> 8);
  case 0x7F4F: return s.cache_pc;
  case 0x7F50: return (uint8_t)(s.wait_ram | (s.wait_rom << 4));
  case 0x7F51: return s.irq;
  case 0x7F52: return s.two_roms;
  case 0x7F53: case 0x7F54: case 0x7F55: case 0x7F56: case 0x7F57:
  case 0x7F59: case 0x7F5B: case 0x7F5C: case 0x7F5D: case 0x7F5E: case 0x7F5F: {
    bool busy = chip_busy();
    return (uint8_t)(s.suspend | (s.i << 1) | ((busy || !s.halt) << 6) | (busy << 7));
  }
  default: break;
  }
  if (r >= 0x7F60 && r <= 0x7F7F) return s.vector[r & 0x1F];
  if ((r >= 0x7F80 && r <= 0x7FAF) || (r >= 0x7FC0 && r <= 0x7FEF)) {
    r &= 0x3F;
    return byte_of(s.gpr[r / 3], (int)(r % 3));
  }
  return 0x00;
}

static void io_write(uint32_t adr, uint8_t val) {
  unsigned r = 0x7C00 | (adr & 0x3FF);
  uint32_t t;
  switch (r) {
  case 0x7F40: case 0x7F41: case 0x7F42: put_byte(&s.dma_source, (int)(r - 0x7F40), val); return;
  case 0x7F43: s.dma_length = (uint16_t)((s.dma_length & 0xFF00) | val); return;
  case 0x7F44: s.dma_length = (uint16_t)((s.dma_length & 0x00FF) | (val << 8)); return;
  case 0x7F45: case 0x7F46: case 0x7F47:
    put_byte(&s.dma_target, (int)(r - 0x7F45), val);
    if (r == 0x7F47 && s.halt) s.dma_enable = 1;
    return;
  case 0x7F48:
    s.cache_page = val & 1;
    if (s.halt) {
      s.pb = s.cache_pb;
      s.cache_preload = 1;
      s.cache_enable = 1;
    }
    return;
  case 0x7F49: case 0x7F4A: case 0x7F4B: put_byte(&s.cache_base, (int)(r - 0x7F49), val); return;
  case 0x7F4C:
    s.cache_lock[0] = val & 1;
    s.cache_lock[1] = (val >> 1) & 1;
    return;
  case 0x7F4D: s.cache_pb = (uint16_t)((s.cache_pb & 0x7F00) | val); return;
  case 0x7F4E: s.cache_pb = (uint16_t)((s.cache_pb & 0x00FF) | ((val & 0x7F) << 8)); return;
  case 0x7F4F:
    s.cache_pc = val;
    if (s.halt) {
      s.halt = 0;
      s.pb = s.cache_pb;
      s.pc = val;
    }
    return;
  case 0x7F50:
    s.wait_ram = val & 7;
    s.wait_rom = (val >> 4) & 7;
    return;
  case 0x7F51:
    s.irq = val & 1;
    if (s.irq) {
      s.i = 0;
      if (s_irq) s_irq(s_irq_user, false);
    }
    return;
  case 0x7F52: s.two_roms = val & 1; return;
  case 0x7F53:
    s.lock = 0;
    s.halt = 1;
    return;
  case 0x7F55: s.suspend = 1; s.suspend_len = 0; return; /* sem prazo */
  case 0x7F56: case 0x7F57: case 0x7F58: case 0x7F59: case 0x7F5A: case 0x7F5B: case 0x7F5C:
    s.suspend = 1;
    s.suspend_len = (uint8_t)((r - 0x7F55) * 32);
    return;
  case 0x7F5D: s.suspend = 0; return;
  case 0x7F5E: s.i = 0; return; /* não solta a linha de IRQ */
  default: break;
  }
  if (r >= 0x7F60 && r <= 0x7F7F) {
    s.vector[r & 0x1F] = val;
    return;
  }
  if ((r >= 0x7F80 && r <= 0x7FAF) || (r >= 0x7FC0 && r <= 0x7FEF)) {
    r &= 0x3F;
    t = s.gpr[r / 3];
    put_byte(&t, (int)(r % 3), val);
    s.gpr[r / 3] = t;
  }
}

/* --- interface --------------------------------------------------------------- */

uint8_t cx4_read(uint16_t adr, uint8_t open_bus, uint64_t now) {
  bool same_instant = now == s.last;
  cx4_sync(now);
  if (is_dram(adr)) return s.dram[adr & 0xFFF];
  if (!is_io(adr)) return open_bus;
  if (same_instant && (adr & 0x3FF) >= 0x353 && (adr & 0x3FF) <= 0x35F && !idle()) {
    /* Código recompilado esperando o chip num laço: o relógio do console não
     * anda entre as leituras. O chip segue sozinho, para o laço acabar. */
    if (s.budget < 0) s.budget = 0;
    s.budget += 64;
    run();
  }
  return io_read(adr);
}

void cx4_write(uint16_t adr, uint8_t val, uint64_t now) {
  cx4_sync(now);
  if (is_dram(adr)) s.dram[adr & 0xFFF] = val;
  else if (is_io(adr)) io_write(adr, val);
}

bool cx4_vector(uint16_t adr, uint8_t *val, uint64_t now) {
  if (!s.transfer && !s.dma_enable && !s.cache_enable) return false;
  cx4_sync(now);
  if (!chip_busy()) return false;
  *val = s.vector[adr & 0x1F];
  return true;
}

bool cx4_detect(const uint8_t *rom, uint32_t size) {
  if (size < 0x8000) return false;
  /* $FFD6 = $F3 (coprocessador próprio, com o tipo em $FFBF), $FFDA = $33
   * (cabeçalho novo) e $FFBF = $10 (Cx4). */
  return rom[0x7FD6] == 0xF3 && rom[0x7FDA] == 0x33 && rom[0x7FBF] == 0x10;
}

void cx4_reset(void) {
  memset(&s, 0, sizeof(s));
  s.halt = 1;
  s.two_roms = 1;
  s.wait_rom = 3;
  s.wait_ram = 3;
}

void cx4_init(const uint8_t *rom, uint32_t size, void (*irq)(void *user, bool on), void *user) {
  s_rom = rom;
  s_rom_mask = size - 1;
  s_irq = irq;
  s_irq_user = user;
  s_instructions = 0;
  cx4_data_rom();
  cx4_reset();
}

uint64_t cx4_instructions(void) { return s_instructions; }

bool cx4_hooks_add(uint32_t page, uint8_t pc, Cx4HookFn fn, void *user) {
  if (s_hook_count == MAX_HOOKS) return false;
  s_hooks[s_hook_count].page = page;
  s_hooks[s_hook_count].pc = pc;
  s_hooks[s_hook_count].fn = fn;
  s_hooks[s_hook_count].user = user;
  s_hook_count++;
  s_hook_at[pc] = 1;
  return true;
}

void cx4_hooks_clear(void) {
  s_hook_count = 0;
  memset(s_hook_at, 0, sizeof(s_hook_at));
}

uint32_t cx4_hook_reg(int r) { return s.gpr[r & 0xF]; }
void cx4_hook_set_reg(int r, uint32_t v) { s.gpr[r & 0xF] = v & M24; }
void cx4_hook_jump(uint8_t pc) { s.pc = pc; }
uint8_t *cx4_ram(void) { return s.dram; }

/* O estado vai inteiro, campo a campo, para não depender do alinhamento. */
void cx4_handle_state(struct StateHandler *sh) {
  uint32_t mul_lo = (uint32_t)s.mul, mul_hi = (uint32_t)(s.mul >> 32);
  uint64_t budget = (uint64_t)s.budget;
  sh_handleWordArray(sh, &s.program[0][0], 512);
  sh_handleByteArray(sh, s.dram, sizeof(s.dram));
  sh_handleByteArray(sh, s.vector, sizeof(s.vector));
  sh_handleBytes(sh, &s.pc, &s.n, &s.z, &s.c, &s.v, &s.i, &s.lock, &s.halt, &s.irq, &s.two_roms, &s.wait_rom,
                 &s.wait_ram, &s.suspend, &s.suspend_len, &s.cache_enable, &s.cache_page, &s.cache_preload,
                 &s.cache_lock[0], &s.cache_lock[1], &s.cache_pc, &s.dma_enable, &s.bus_enable, &s.bus_reading,
                 &s.bus_writing, &s.bus_pending, &s.transfer, NULL);
  sh_handleWords(sh, &s.pb, &s.p, &s.cache_pb, &s.dma_length, NULL);
  sh_handleInts(sh, &s.a, &s.mdr, &s.rom, &s.ram, &s.mar, &s.dpr, &mul_lo, &mul_hi, &s.cache_addr[0],
                &s.cache_addr[1], &s.cache_base, &s.dma_source, &s.dma_target, &s.bus_addr, NULL);
  for (int i = 0; i < 16; i++) sh_handleInts(sh, &s.gpr[i], NULL);
  for (int i = 0; i < 8; i++) sh_handleInts(sh, &s.stack[i], NULL);
  sh_handleLongLongs(sh, &s.last, &s.frac, &budget, NULL);
  s.mul = ((uint64_t)mul_hi << 32) | mul_lo;
  s.budget = (int64_t)budget;
}

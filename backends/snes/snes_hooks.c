/* Ganchos de PC: ver snes_hooks.h. */
#include "snes_hooks.h"

#include <stdio.h>
#include <string.h>

/* LakeSnes (vem com o snesrecomp). */
#include "cpu.h"
#include "snes.h"

extern bool (*g_cpuRecompHook)(Cpu *);

#define MAX_HOOKS 64

static struct {
  uint32_t addr;
  SnesHookFn fn;
  void *user;
} s_hooks[MAX_HOOKS];
static int s_count;
static uint8_t s_filter[0x10000 / 8]; /* bit por endereço baixo: corta a busca */
static bool (*s_prev)(Cpu *);
static bool s_installed;

/* Vigia de RAM (snes_hooks_watch): confere o byte a cada instrução. */
#define MAX_WATCH 8
static struct {
  uint32_t addr;
  uint8_t last;
} s_watch[MAX_WATCH];
static int s_watch_n;
static uint32_t s_watch_pc; /* instrução anterior: a que gravou */

static void watch_step(Cpu *cpu) {
  const uint8_t *ram = ((Snes *)cpu->mem)->ram;
  for (int i = 0; i < s_watch_n; i++) {
    uint8_t v = ram[s_watch[i].addr];
    if (v == s_watch[i].last) continue;
    fprintf(stderr, "vigia: $%05X %02X -> %02X em $%06X\n", (unsigned)s_watch[i].addr, s_watch[i].last, v,
            (unsigned)s_watch_pc);
    s_watch[i].last = v;
  }
  s_watch_pc = ((uint32_t)cpu->k << 16) | cpu->pc;
}

void snes_hooks_watch(uint32_t wram_addr) {
  if (s_watch_n == MAX_WATCH) return;
  s_watch[s_watch_n].addr = wram_addr & 0x1FFFF;
  s_watch[s_watch_n++].last = 0;
}

static bool hook(Cpu *cpu) {
  uint16_t pc = cpu->pc;
  if (s_watch_n) watch_step(cpu);
  if ((s_filter[pc >> 3] >> (pc & 7)) & 1) {
    uint32_t full = ((uint32_t)cpu->k << 16) | pc;
    for (int i = 0; i < s_count; i++)
      if (s_hooks[i].addr == full && s_hooks[i].fn((SnesHookCpu *)cpu, s_hooks[i].user)) return true;
  }
  return s_prev ? s_prev(cpu) : false;
}

bool snes_hooks_add(uint32_t addr, SnesHookFn fn, void *user) {
  /* O mesmo gancho de novo (o jogo recomeçado pelo hub): já está. */
  for (int i = 0; i < s_count; i++)
    if (s_hooks[i].addr == addr && s_hooks[i].fn == fn && s_hooks[i].user == user) return true;
  if (s_count == MAX_HOOKS) {
    fprintf(stderr, "snes_hooks: ganchos demais\n");
    return false;
  }
  s_hooks[s_count].addr = addr;
  s_hooks[s_count].fn = fn;
  s_hooks[s_count].user = user;
  s_count++;
  uint16_t lo = (uint16_t)addr;
  s_filter[lo >> 3] |= (uint8_t)(1u << (lo & 7));
  return true;
}

void snes_hooks_clear(void) {
  s_count = 0;
  memset(s_filter, 0, sizeof(s_filter));
}

void snes_hooks_install(void) {
  if (s_installed || (!s_count && !s_watch_n)) return;
  s_prev = g_cpuRecompHook;
  g_cpuRecompHook = hook;
  s_installed = true;
}

uint16_t snes_hook_a(const SnesHookCpu *c) { return ((const Cpu *)c)->a; }
uint16_t snes_hook_x(const SnesHookCpu *c) { return ((const Cpu *)c)->x; }
uint16_t snes_hook_y(const SnesHookCpu *c) { return ((const Cpu *)c)->y; }
uint16_t snes_hook_dp(const SnesHookCpu *c) { return ((const Cpu *)c)->dp; }

void snes_hook_set_a8(SnesHookCpu *c, uint8_t v) {
  Cpu *cpu = (Cpu *)c;
  cpu->a = (uint16_t)((cpu->a & 0xFF00) | v);
}

void snes_hook_set_a(SnesHookCpu *c, uint16_t v) {
  Cpu *cpu = (Cpu *)c;
  cpu->a = v;
}

void snes_hook_set_y(SnesHookCpu *c, uint16_t v) {
  Cpu *cpu = (Cpu *)c;
  cpu->y = cpu->xf ? (uint16_t)(v & 0xFF) : v;
}

uint8_t snes_hook_read8(SnesHookCpu *c, uint32_t addr) { return snes_read((Snes *)((Cpu *)c)->mem, addr & 0xFFFFFF); }
uint8_t snes_hook_db(const SnesHookCpu *c) { return ((const Cpu *)c)->db; }

void snes_hook_set_carry(SnesHookCpu *c, bool on) { ((Cpu *)c)->c = on; }

void snes_hook_jump(SnesHookCpu *c, uint32_t addr) {
  Cpu *cpu = (Cpu *)c;
  cpu->k = (uint8_t)(addr >> 16);
  cpu->pc = (uint16_t)addr;
}

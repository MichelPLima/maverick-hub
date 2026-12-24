/* Overclock da CPU emulada: ver snes_overclock.h. */
#include "snes_overclock.h"

#include <stdbool.h>

/* LakeSnes (vem com o snesrecomp). */
#include "cpu.h"
#include "dma.h"
#include "snes.h"

extern Snes *snesrecomp_get_snes(void);

static int s_factor = 1;   /* em vigor: o da opção ou o do trecho acelerado */
static int s_option = 1;   /* o do jogo inteiro (snes_overclock_set) */
static int s_section = 1;  /* o do trecho (snes_overclock_section) */
static bool s_hold;        /* o do jogo inteiro suspenso (snes_overclock_hold) */
static int s_debt; /* ciclos de CPU ainda não convertidos em tempo do console */
static uint32_t s_idle_first = 1, s_idle_last = 0;
static Cpu *s_cpu; /* a CPU com os handlers trocados */

/* O mesmo que snes_getAccessTime do LakeSnes (static lá). */
static int access_time(const Snes *snes, uint32_t adr) {
  uint8_t bank = (uint8_t)(adr >> 16);
  adr &= 0xFFFF;
  if ((bank < 0x40 || (bank >= 0x80 && bank < 0xC0)) && adr < 0x8000) {
    if (adr < 0x2000 || adr >= 0x6000) return 8;
    if (adr < 0x4000 || adr >= 0x4200) return 6;
    return 12;
  }
  return (snes->fastMem && bank >= 0x80) ? 6 : 8;
}

static bool in_idle_loop(const Snes *snes) {
  uint32_t pc = ((uint32_t)snes->cpu->k << 16) | snes->cpu->pc;
  return pc >= s_idle_first && pc <= s_idle_last;
}

/* Anda o console: os ciclos inteiros no laço de espera; fora dele, 1/F, com
 * o resto guardado para o próximo acesso (o console anda de 2 em 2). */
static void advance(Snes *snes, int cycles) {
  if (s_factor <= 1 || in_idle_loop(snes)) {
    snes_runCycles(snes, cycles);
    return;
  }
  s_debt += cycles;
  int run = (s_debt / s_factor) & ~1;
  if (run <= 0) return;
  s_debt -= run * s_factor;
  snes_runCycles(snes, run);
}

static uint8_t oc_read(void *mem, uint32_t adr) {
  Snes *snes = (Snes *)mem;
  int cycles = access_time(snes, adr);
  dma_handleDma(snes->dma, cycles);
  advance(snes, cycles);
  return snes_read(snes, adr);
}

static void oc_write(void *mem, uint32_t adr, uint8_t val) {
  Snes *snes = (Snes *)mem;
  int cycles = access_time(snes, adr);
  dma_handleDma(snes->dma, cycles);
  advance(snes, cycles);
  snes_write(snes, adr, val);
}

/* WAI e STP (waiting): tempo de verdade, nada a acelerar. */
static void oc_idle(void *mem, bool waiting) {
  Snes *snes = (Snes *)mem;
  dma_handleDma(snes->dma, 6);
  if (waiting) snes_runCycles(snes, 6);
  else advance(snes, 6);
}

static void apply(void) {
  int option = s_hold ? 1 : s_option;
  int factor = s_section > option ? s_section : option;
  if (factor == s_factor) return;
  Snes *snes = snesrecomp_get_snes();
  s_factor = factor;
  s_debt = 0;
  if (!snes) return;
  Cpu *cpu = snes->cpu;
  if (s_factor > 1) {
    cpu->read = oc_read;
    cpu->write = oc_write;
    cpu->idle = oc_idle;
    s_cpu = cpu;
  } else if (s_cpu == cpu) {
    cpu->read = snes_cpuRead;
    cpu->write = snes_cpuWrite;
    cpu->idle = snes_cpuIdle;
    s_cpu = NULL;
  }
}

void snes_overclock_set(int factor) {
  s_option = factor > 1 ? factor : 1;
  s_section = 1;
  s_hold = false;
  s_factor = 0; /* o console pode ser outro: aplica sempre */
  apply();
}

void snes_overclock_section(int factor) {
  s_section = factor > 1 ? factor : 1;
  apply();
}

void snes_overclock_hold(bool hold) {
  if (hold == s_hold) return;
  s_hold = hold;
  apply();
}

int snes_overclock_get(void) { return s_option; }

void snes_overclock_set_idle(uint32_t first, uint32_t last) {
  s_idle_first = first;
  s_idle_last = last;
}

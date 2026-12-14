/* Chamadas do código gerado com fallback sem sentinela: ver snes_call.h.
 *
 * O laço de interpretação segue a ideia do recomp_interp_call do snesrecomp
 * (MIT, third_party/snesrecomp): tratadores de memória sem temporização,
 * APU adiantado nas portas $2140-$2143 e posição do PPU adiantada ao ler
 * $4212. A detecção do fim e o tratamento de interrupções são outros. */
#include "snes_call.h"

#include <stdio.h>
#include <stdlib.h>

#include <snesrecomp/bus.h>
#include <snesrecomp/cpu.h>
#include <snesrecomp/func_table.h>

/* LakeSnes (vem com o snesrecomp). */
#include "apu.h"
#include "cpu.h"
#include "snes.h"

extern Snes *snesrecomp_get_snes(void);
extern bool (*g_cpuRecompHook)(Cpu *);

#define MAX_OPS 20000000L

static struct {
  unsigned long interpreted, deferred_nmi, deferred_irq, aborted;
} s_stats;

/* --------------------------------------------------------------------------
 * Memória sem temporização
 * ------------------------------------------------------------------------ */

static void apu_catchup(Snes *snes, uint32_t adr) {
  uint16_t a = (uint16_t)adr;
  /* Handshake com o SPC700: o APU anda um pouco a cada acesso às portas. */
  if (a >= 0x2140 && a <= 0x2143 && snes->apu) apu_runCycles(snes->apu, 64);
}

/* Laços de espera em $4212 (H/V-blank e leitura automática do controle):
 * sem temporização o PPU não anda, então cada leitura avança 192 ciclos
 * mestres. O contador da leitura automática (bit 0) anda junto. */
static void hvbjoy_advance(Snes *snes, uint32_t adr) {
  if ((uint16_t)adr != 0x4212 || (adr & 0x400000)) return;
  snes->autoJoyTimer = snes->autoJoyTimer > 192 ? (uint16_t)(snes->autoJoyTimer - 192) : 0;
  snes->hPos += 192;
  if (snes->hPos >= 1364) {
    snes->hPos -= 1364;
    snes->vPos++;
    if (snes->vPos >= 262) snes->vPos = 0;
    snes->inVblank = snes->vPos >= 225;
  }
}

static uint8_t untimed_read(void *mem, uint32_t adr) {
  Snes *snes = (Snes *)mem;
  apu_catchup(snes, adr);
  hvbjoy_advance(snes, adr);
  return bus_read8((uint8_t)(adr >> 16), (uint16_t)adr);
}

static void untimed_write(void *mem, uint32_t adr, uint8_t val) {
  apu_catchup((Snes *)mem, adr);
  bus_write8((uint8_t)(adr >> 16), (uint16_t)adr, val);
}

static void untimed_idle(void *mem, bool waiting) {
  (void)mem;
  (void)waiting;
}

/* --------------------------------------------------------------------------
 * Registradores: g_cpu (código gerado) <-> CPU do LakeSnes
 * ------------------------------------------------------------------------ */

static void to_lake(Cpu *c) {
  c->a = g_cpu.C;
  c->x = g_cpu.X;
  c->y = g_cpu.Y;
  c->sp = g_cpu.S;
  c->dp = g_cpu.DP;
  c->db = g_cpu.DB;
  c->k = g_cpu.PB;
  c->c = g_cpu.flag_C;
  c->z = g_cpu.flag_Z;
  c->i = g_cpu.flag_I;
  c->d = g_cpu.flag_D;
  c->xf = g_cpu.flag_X;
  c->mf = g_cpu.flag_M;
  c->v = g_cpu.flag_V;
  c->n = g_cpu.flag_N;
  c->e = g_cpu.flag_E;
}

static void from_lake(const Cpu *c) {
  g_cpu.C = c->a;
  g_cpu.X = c->x;
  g_cpu.Y = c->y;
  g_cpu.S = c->sp;
  g_cpu.DP = c->dp;
  g_cpu.DB = c->db;
  g_cpu.PB = c->k;
  g_cpu.flag_C = c->c;
  g_cpu.flag_Z = c->z;
  g_cpu.flag_I = c->i;
  g_cpu.flag_D = c->d;
  g_cpu.flag_X = c->xf;
  g_cpu.flag_M = c->mf;
  g_cpu.flag_V = c->v;
  g_cpu.flag_N = c->n;
  g_cpu.flag_E = c->e;
}

/* --------------------------------------------------------------------------
 * Interpretação a partir da pilha como está
 * ------------------------------------------------------------------------ */

/* O gancho da CPU (interceptação de rotinas com versão nativa) passa por
 * aqui, para saber quando uma instrução foi trocada por uma rotina nativa e o
 * RTS simulado dela. Instalado na primeira interpretação e não sai mais: com
 * fibers, uma interpretação pode ser suspensa no meio e outra começar. */
static bool (*s_inner_hook)(Cpu *);
static unsigned long s_hook_hits;

static bool hook_wrapper(Cpu *c) {
  bool r = s_inner_hook && s_inner_hook(c);
  s_hook_hits += r;
  return r;
}

static void interpret(uint32_t snes_addr) {
  Snes *snes = snesrecomp_get_snes();
  if (!snes || !snes->cpu) return;
  Cpu *c = snes->cpu;
  s_stats.interpreted++;

  void *saved_mem = c->mem;
  CpuReadHandler saved_read = c->read;
  CpuWriteHandler saved_write = c->write;
  CpuIdleHandler saved_idle = c->idle;
  c->mem = snes;
  c->read = untimed_read;
  c->write = untimed_write;
  c->idle = untimed_idle;

  to_lake(c);
  /* Interrupções já pedidas ficam para depois, como as que surgirem agora. */
  bool nmi = c->nmiWanted;
  c->nmiWanted = false;
  c->intWanted = false;
  c->waiting = false;
  c->stopped = false;

  const uint16_t entry_sp = c->sp;
  c->k = (uint8_t)(snes_addr >> 16);
  c->pc = (uint16_t)snes_addr;

  if (g_cpuRecompHook && g_cpuRecompHook != hook_wrapper) {
    s_inner_hook = g_cpuRecompHook;
    g_cpuRecompHook = hook_wrapper;
  }
  bool irq = false;

  long ops = 0;
  for (;;) {
    uint8_t op = bus_read8(c->k, c->pc);
    unsigned long hits = s_hook_hits;
    cpu_runOpcode(c);
    bool hooked = s_hook_hits != hits;
    if (c->nmiWanted) {
      nmi = true;
      c->nmiWanted = false;
      s_stats.deferred_nmi++;
    }
    if (c->intWanted) {
      irq |= c->irqWanted;
      c->intWanted = false;
    }
    /* RTS, RTL ou RTI (de verdade, ou simulado pelo gancho depois de uma
     * rotina nativa alcançada por JMP) que tirou da pilha o quadro em que a
     * rotina começou: o retorno empilhado pelo código gerado, ou o do
     * chamador numa chamada de cauda. Um PLA do endereço de retorno não
     * conta. */
    if ((hooked || op == 0x60 || op == 0x6B || op == 0x40) && (int16_t)(c->sp - entry_sp) > 0) break;
    if (c->waiting || c->stopped || ++ops > MAX_OPS) {
      fprintf(stderr, "snes_call: $%06X %s (pc=%02X:%04X sp=%04X, entrada %04X); abortada\n",
              (unsigned)snes_addr, ops > MAX_OPS ? "passou do limite de instruções" : "executou WAI/STP",
              c->k, c->pc, c->sp, entry_sp);
      s_stats.aborted++;
      c->waiting = false;
      c->stopped = false;
      break;
    }
  }

  /* O código gerado desempilha o retorno ele mesmo (ou volta para quem
   * empilhou, numa chamada de cauda): devolve o S de entrada. O PB que o
   * RTS/RTL deixou é o do chamador. */
  s_stats.deferred_irq += irq;
  c->sp = entry_sp;
  from_lake(c);

  c->nmiWanted = nmi;
  c->intWanted = c->nmiWanted || (c->irqWanted && !c->i);
  c->mem = saved_mem;
  c->read = saved_read;
  c->write = saved_write;
  c->idle = saved_idle;
}

static bool dispatch(uint32_t snes_addr, bool is_long) {
  if (recomp_interp_force()) /* validação lockstep: o caminho do snesrecomp */
    return is_long ? func_table_call(snes_addr) : func_table_call_jsr(snes_addr);
  snes_func_t fn = func_table_lookup(snes_addr);
  if (fn) {
    fn();
    return true;
  }
  interpret(snes_addr);
  return true;
}

bool snes_call_jsr(uint32_t snes_addr) { return dispatch(snes_addr, false); }
bool snes_call_jsl(uint32_t snes_addr) { return dispatch(snes_addr, true); }

void snes_call_report(void) {
  fprintf(stderr, "snes_call: %lu chamadas interpretadas, %lu NMI e %lu IRQ adiados, %lu abortadas\n",
          s_stats.interpreted, s_stats.deferred_nmi, s_stats.deferred_irq, s_stats.aborted);
}

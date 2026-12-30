/* Tarefas cooperativas em fibers: ver task_fibers.h. */
#include "task_fibers.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <snesrecomp/bus.h>
#include <snesrecomp/cpu.h>
#include <snesrecomp/func_table.h>

/* LakeSnes (vem com o snesrecomp). */
#include "cpu.h"
#include "snes.h"

#include "fiber/fiber.h"

extern Snes *snesrecomp_get_snes(void);
extern bool (*g_cpuRecompHook)(Cpu *);

/* --------------------------------------------------------------------------
 * Registradores: g_cpu (código gerado) <-> CPU do LakeSnes
 * ------------------------------------------------------------------------ */

static void sync_to_lake(Cpu *c) {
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

static void sync_from_lake(const Cpu *c) {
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

static Cpu *lake_cpu(void) {
  Snes *s = snesrecomp_get_snes();
  return s ? s->cpu : NULL;
}

/* Simula o RTS (JSR) ou RTL (JSL) que termina a rotina interceptada em
 * `addr`. No RTS o banco é o da própria rotina: o PB que o código gerado
 * deixa em g_cpu não serve, porque uma chamada ao interpretador de fallback
 * por JSL termina com o RTL do retorno sentinela, que leva o PB a $00. */
static void simulate_return(Cpu *c, uint32_t addr, bool is_long) {
  c->k = (uint8_t)(addr >> 16);
  uint16_t sp = c->sp;
  uint16_t lo = bus_read8(0x00, (uint16_t)(sp + 1));
  uint16_t hi = bus_read8(0x00, (uint16_t)(sp + 2));
  c->pc = (uint16_t)((lo | (hi << 8)) + 1);
  if (is_long) {
    c->k = bus_read8(0x00, (uint16_t)(sp + 3));
    c->sp = (uint16_t)(sp + 3);
  } else {
    c->sp = (uint16_t)(sp + 2);
  }
}

/* --------------------------------------------------------------------------
 * Tabela de interceptação (hash aberto + filtro rápido pelo endereço baixo)
 * ------------------------------------------------------------------------ */

typedef struct Intercept {
  uint32_t addr; /* 0 = vazio (nenhuma rotina fica em $000000) */
  bool is_long;
  uint8_t entry_mx; /* bits M/X do P de entrada esperado */
  snes_func_t fn;
} Intercept;

#define ICPT_SIZE 8192 /* potência de 2 */
static Intercept s_icpt[ICPT_SIZE];
static int s_icpt_n;
static uint8_t s_icpt_filter[0x10000 / 8];

/* Endereços baixos em que o gancho tem algo a fazer: rotinas interceptadas,
 * yields, saídas, início de tarefa e retomadas. O gancho roda antes de cada
 * instrução emulada, e fora destes endereços ele só passa adiante. Um bit a
 * mais só custa a verificação inteira, então nenhum é apagado. */
static uint8_t s_pc_filter[0x10000 / 8];

static void filter_add(uint32_t pc) {
  uint16_t lo = (uint16_t)pc;
  s_pc_filter[lo >> 3] |= (uint8_t)(1u << (lo & 7));
}

static uint32_t icpt_hash(uint32_t a) {
  a = ((a >> 16) ^ a) * 0x45D9F3Bu;
  a = ((a >> 16) ^ a) * 0x45D9F3Bu;
  return ((a >> 16) ^ a) & (ICPT_SIZE - 1);
}

static Intercept *icpt_find(uint32_t addr) {
  uint16_t lo = (uint16_t)addr;
  if (!(s_icpt_filter[lo >> 3] & (1u << (lo & 7)))) return NULL;
  for (uint32_t i = icpt_hash(addr), n = 0; n < ICPT_SIZE; i = (i + 1) & (ICPT_SIZE - 1), n++) {
    if (s_icpt[i].addr == addr) return &s_icpt[i];
    if (s_icpt[i].addr == 0) return NULL;
  }
  return NULL;
}

void snes_tasks_add_intercept(uint32_t addr, bool is_long, uint8_t entry_mx) {
  if (addr == 0 || icpt_find(addr)) return;
  if (s_icpt_n >= ICPT_SIZE / 2) {
    fprintf(stderr, "task_fibers: tabela de interceptação cheia\n");
    return;
  }
  for (uint32_t i = icpt_hash(addr);; i = (i + 1) & (ICPT_SIZE - 1)) {
    if (s_icpt[i].addr == 0) {
      s_icpt[i].addr = addr;
      s_icpt[i].is_long = is_long;
      s_icpt[i].entry_mx = (uint8_t)(entry_mx & 0x30);
      s_icpt[i].fn = NULL; /* resolvido no primeiro uso */
      s_icpt_n++;
      break;
    }
  }
  uint16_t lo = (uint16_t)addr;
  s_icpt_filter[lo >> 3] |= (uint8_t)(1u << (lo & 7));
  filter_add(addr);
}

/* --------------------------------------------------------------------------
 * Jobs: uma fiber que roda uma rotina interceptada
 * ------------------------------------------------------------------------ */

typedef enum JobState {
  JOB_IDLE,      /* no pool, sem trabalho */
  JOB_RUNNING,   /* rodando ou prestes a rodar */
  JOB_FINISHED,  /* a rotina terminou: falta simular o retorno */
  JOB_SUSPENDED, /* cedeu a vez num yield: espera (resume_pc, resume_sp) */
  JOB_DEAD       /* saiu da tarefa: a fiber será destruída */
} JobState;

typedef struct Job {
  CoFiber *fiber;
  JobState state;
  const Intercept *entry;
  uint8_t task;
  uint32_t resume_pc;
  uint16_t resume_sp;
  /* Tratadores de memória da CPU no momento da suspensão (os do
   * interpretador de fallback, se a suspensão aconteceu dentro dele). */
  void *saved_mem;
  CpuReadHandler saved_read;
  CpuWriteHandler saved_write;
  CpuIdleHandler saved_idle;
  struct Job *next_free;
} Job;

static SnesTaskConfig s_cfg;
static bool (*s_prev_hook)(Cpu *);
static Job *s_cur;          /* job rodando agora (NULL = gancho no nível do laço da CPU) */
static Job *s_free;         /* pool de jobs ociosos */
static Job *s_by_task[256]; /* job suspenso por identificador de tarefa */
static int s_suspended_n;
static uint32_t s_expect_pc = 0xFFFFFFFFu; /* destino de uma troca recém-feita */

/* Tratadores de memória temporizados (os do laço normal da CPU). */
static void *s_timed_mem;
static CpuReadHandler s_timed_read;
static CpuWriteHandler s_timed_write;
static CpuIdleHandler s_timed_idle;

static struct {
  unsigned long mx_mismatch, hits, direct_nested, fibers_created, suspends_native, suspends_interp, resumes,
      exits, discards_start, discards_yield, discards_replaced, outside_fiber;
  int live_max, live;
} s_stats;

static uint8_t current_task(void) {
  return bus_read8((uint8_t)(s_cfg.task_id_addr >> 16), (uint16_t)s_cfg.task_id_addr);
}

static bool is_yield_point(uint32_t pc) {
  for (int i = 0; i < s_cfg.yield_count; i++)
    if (s_cfg.yield_points[i] == pc) return true;
  for (int i = 0; i < s_cfg.exit_count; i++)
    if (s_cfg.exit_points[i] == pc) return true;
  return false;
}

static void job_destroy(Job *j) {
  cofiber_destroy(j->fiber);
  free(j);
  s_stats.live--;
}

static void discard_task(uint8_t task, unsigned long *counter) {
  Job *j = s_by_task[task];
  if (!j) return;
  s_by_task[task] = NULL;
  s_suspended_n--;
  job_destroy(j);
  (*counter)++;
}

static void job_main(void *arg);

static Job *job_get(void) {
  Job *j = s_free;
  if (j) {
    s_free = j->next_free;
    return j;
  }
  j = (Job *)calloc(1, sizeof(*j));
  if (!j) return NULL;
  j->fiber = cofiber_create(s_cfg.fiber_stack, job_main, j);
  if (!j->fiber) {
    free(j);
    return NULL;
  }
  s_stats.fibers_created++;
  if (++s_stats.live > s_stats.live_max) s_stats.live_max = s_stats.live;
  return j;
}

/* Corpo de cada fiber: roda uma rotina por vez, para sempre. */
static void job_main(void *arg) {
  Job *self = (Job *)arg;
  for (;;) {
    Cpu *c = lake_cpu();
    sync_from_lake(c);
    self->entry->fn();
    sync_to_lake(c);
    self->state = JOB_FINISHED;
    cofiber_switch(cofiber_main());
  }
}

/* Continua um job (novo ou suspenso) a partir do laço da CPU. */
static bool job_run(Job *j, Cpu *c) {
  s_timed_mem = c->mem;
  s_timed_read = c->read;
  s_timed_write = c->write;
  s_timed_idle = c->idle;
  j->state = JOB_RUNNING;
  s_cur = j;
  cofiber_switch(j->fiber);
  s_cur = NULL;
  switch (j->state) {
  case JOB_FINISHED:
    simulate_return(c, j->entry->addr, j->entry->is_long);
    j->state = JOB_IDLE;
    j->entry = NULL;
    j->next_free = s_free;
    s_free = j;
    break;
  case JOB_SUSPENDED:
    if (s_by_task[j->task] && s_by_task[j->task] != j)
      discard_task(j->task, &s_stats.discards_replaced);
    if (!s_by_task[j->task]) s_suspended_n++;
    s_by_task[j->task] = j;
    break;
  case JOB_DEAD:
    job_destroy(j);
    break;
  default:
    fprintf(stderr, "task_fibers: job voltou em estado inesperado %d\n", (int)j->state);
    abort();
  }
  return true;
}

/* Suspende o job atual: a CPU emulada já está apontando para `target`, com
 * os registradores do momento da chamada. Volta quando a tarefa for retomada. */
static void job_suspend(Cpu *c, uint32_t target, bool is_exit) {
  Job *j = s_cur;
  j->task = current_task();
  if (is_exit) {
    j->state = JOB_DEAD;
    s_stats.exits++;
  } else {
    uint16_t lo = bus_read8(0x00, (uint16_t)(c->sp + 1));
    uint16_t hi = bus_read8(0x00, (uint16_t)(c->sp + 2));
    j->resume_pc = (target & 0xFF0000u) | (uint16_t)((lo | (hi << 8)) + 1);
    j->resume_sp = (uint16_t)(c->sp + 2);
    filter_add(j->resume_pc);
    j->state = JOB_SUSPENDED;
  }
  j->saved_mem = c->mem;
  j->saved_read = c->read;
  j->saved_write = c->write;
  j->saved_idle = c->idle;
  c->mem = s_timed_mem;
  c->read = s_timed_read;
  c->write = s_timed_write;
  c->idle = s_timed_idle;
  s_expect_pc = target;
  cofiber_switch(cofiber_main());
  /* Retomado: a CPU está logo depois do RTS do yield original. */
  c->mem = j->saved_mem;
  c->read = j->saved_read;
  c->write = j->saved_write;
  c->idle = j->saved_idle;
}

static bool is_exit_point(uint32_t pc) {
  for (int i = 0; i < s_cfg.exit_count; i++)
    if (s_cfg.exit_points[i] == pc) return true;
  return false;
}

/* Chamado pelo código recompilado (via tabela de despacho) num ponto de yield. */
static void handoff_native(uint32_t target) {
  Cpu *c = lake_cpu();
  if (!s_cur || !c) {
    /* Não deveria acontecer: toda rotina interceptada roda numa fiber. */
    if (s_stats.outside_fiber++ == 0)
      fprintf(stderr, "task_fibers: yield $%06X fora de fiber; usando o interpretador\n",
              (unsigned)target);
    recomp_interp_call(target, false);
    return;
  }
  sync_to_lake(c);
  c->k = (uint8_t)(target >> 16);
  c->pc = (uint16_t)target;
  s_stats.suspends_native++;
  job_suspend(c, target, is_exit_point(target));
  /* O RTS original já tirou o endereço de retorno; o código gerado tira de
   * novo depois desta chamada (g_cpu.S += 2), então devolve os 2 bytes. */
  sync_from_lake(c);
  g_cpu.S = (uint16_t)(c->sp - 2);
}

#define HANDOFF_STUB(n) \
  static void handoff_stub_##n(void) { handoff_native(s_points[n]); }
static uint32_t s_points[2 * SNES_TASKS_MAX_POINTS];
HANDOFF_STUB(0) HANDOFF_STUB(1) HANDOFF_STUB(2) HANDOFF_STUB(3) HANDOFF_STUB(4)
HANDOFF_STUB(5) HANDOFF_STUB(6) HANDOFF_STUB(7) HANDOFF_STUB(8) HANDOFF_STUB(9)
HANDOFF_STUB(10) HANDOFF_STUB(11) HANDOFF_STUB(12) HANDOFF_STUB(13) HANDOFF_STUB(14)
HANDOFF_STUB(15) HANDOFF_STUB(16) HANDOFF_STUB(17) HANDOFF_STUB(18) HANDOFF_STUB(19)
HANDOFF_STUB(20) HANDOFF_STUB(21) HANDOFF_STUB(22) HANDOFF_STUB(23) HANDOFF_STUB(24)
HANDOFF_STUB(25) HANDOFF_STUB(26) HANDOFF_STUB(27) HANDOFF_STUB(28) HANDOFF_STUB(29)
HANDOFF_STUB(30) HANDOFF_STUB(31)
static const snes_func_t s_stubs[2 * SNES_TASKS_MAX_POINTS] = {
    handoff_stub_0,  handoff_stub_1,  handoff_stub_2,  handoff_stub_3,  handoff_stub_4,
    handoff_stub_5,  handoff_stub_6,  handoff_stub_7,  handoff_stub_8,  handoff_stub_9,
    handoff_stub_10, handoff_stub_11, handoff_stub_12, handoff_stub_13, handoff_stub_14,
    handoff_stub_15, handoff_stub_16, handoff_stub_17, handoff_stub_18, handoff_stub_19,
    handoff_stub_20, handoff_stub_21, handoff_stub_22, handoff_stub_23, handoff_stub_24,
    handoff_stub_25, handoff_stub_26, handoff_stub_27, handoff_stub_28, handoff_stub_29,
    handoff_stub_30, handoff_stub_31};

/* Roda uma rotina interceptada direto na pilha atual (dentro de uma fiber,
 * quando o interpretador de fallback chega a ela). */
static void run_direct(const Intercept *e, Cpu *c) {
  sync_from_lake(c);
  e->fn();
  sync_to_lake(c);
  simulate_return(c, e->addr, e->is_long);
  s_stats.direct_nested++;
}

/* --------------------------------------------------------------------------
 * Gancho da CPU (chamado antes de cada opcode)
 * ------------------------------------------------------------------------ */

/* Depuração: MMX_TRAP_PC=808097 guarda os últimos PCs vistos pelo gancho e
 * os imprime quando a CPU chega a esse endereço (uma vez). Eventos de
 * interceptação aparecem marcados com '*'. */
#define TRACE_N 256
static long s_trap_pc = -2;
static uint32_t s_trace[TRACE_N];
static uint16_t s_trace_sp[TRACE_N];
static unsigned s_trace_i;

static void trace_note(uint32_t v, uint16_t sp) {
  s_trace[s_trace_i % TRACE_N] = v;
  s_trace_sp[s_trace_i % TRACE_N] = sp;
  s_trace_i++;
}

static void trace_check(Cpu *c, uint32_t pc) {
  if (s_trap_pc == -2) {
    const char *e = getenv("MMX_TRAP_PC");
    s_trap_pc = e ? strtol(e, NULL, 16) : -1;
  }
  if (s_trap_pc < 0) return;
  trace_note(pc | (s_cur ? 0x01000000u : 0), c->sp);
  if (pc != (uint32_t)s_trap_pc) return;
  fprintf(stderr, "task_fibers: armadilha $%06X (quadro %u); últimos PCs (+ = dentro de fiber, * = interceptada):\n",
          (unsigned)pc, (unsigned)snesrecomp_get_snes()->frames);
  unsigned start = s_trace_i > TRACE_N ? s_trace_i - TRACE_N : 0;
  for (unsigned i = start; i < s_trace_i; i++) {
    uint32_t v = s_trace[i % TRACE_N];
    fprintf(stderr, " %s%06X/%04X", (v & 0x02000000u) ? "*" : ((v & 0x01000000u) ? "+" : ""),
            (unsigned)(v & 0xFFFFFF), s_trace_sp[i % TRACE_N]);
    if ((i - start) % 8 == 7) fprintf(stderr, "\n");
  }
  fprintf(stderr, "\n");
  s_trap_pc = -1;
}

/* A rotina interceptada em `pc`, se houver e se as larguras de M/X atuais
 * forem as do código gerado. */
static Intercept *usable_intercept(Cpu *c, uint32_t pc) {
  Intercept *e = icpt_find(pc);
  if (!e) return NULL;
  if (s_trap_pc >= 0) s_trace[(s_trace_i - 1) % TRACE_N] |= 0x02000000u;
  uint8_t mx = (uint8_t)((c->mf ? 0x20 : 0) | (c->xf ? 0x10 : 0));
  if (mx != e->entry_mx) {
    if (s_stats.mx_mismatch++ < 8)
      fprintf(stderr, "task_fibers: $%06X alcançada com M/X=%02X, gerada para %02X: roda o original\n",
              (unsigned)pc, mx, e->entry_mx);
    return NULL;
  }
  if (!e->fn) e->fn = func_table_lookup(pc);
  return e->fn ? e : NULL;
}

static bool task_hook(Cpu *c) {
  uint32_t pc = ((uint32_t)c->k << 16) | c->pc;
  if (s_trap_pc != -1) trace_check(c, pc);
  if (!(s_pc_filter[c->pc >> 3] & (1u << (c->pc & 7)))) return s_prev_hook ? s_prev_hook(c) : false;

  if (s_cur) {
    /* Dentro de uma fiber: quem está executando é o interpretador de fallback. */
    if (is_yield_point(pc)) {
      s_stats.suspends_interp++;
      job_suspend(c, pc, is_exit_point(pc));
      return true; /* retomado: a CPU já está depois do RTS do yield */
    }
    Intercept *e = usable_intercept(c, pc);
    if (e) {
      run_direct(e, c);
      return true;
    }
    return s_prev_hook ? s_prev_hook(c) : false;
  }

  /* Laço normal da CPU. Primeiro: é a volta de uma tarefa suspensa? */
  if (s_suspended_n) {
    Job *j = s_by_task[current_task()];
    if (j && j->resume_pc == pc && j->resume_sp == c->sp) {
      s_by_task[j->task] = NULL;
      s_suspended_n--;
      s_stats.resumes++;
      return job_run(j, c);
    }
  }

  /* Fibers órfãs: tarefa reiniciada, ou que cedeu a vez sem passar por elas. */
  if (pc == s_cfg.task_start_pc) discard_task((uint8_t)c->x, &s_stats.discards_start);
  if (is_yield_point(pc)) {
    if (pc == s_expect_pc)
      s_expect_pc = 0xFFFFFFFFu;
    else
      discard_task(current_task(), &s_stats.discards_yield);
  }

  Intercept *e = usable_intercept(c, pc);
  if (e) {
    Job *j = job_get();
    if (j) {
      j->entry = e;
      s_stats.hits++;
      return job_run(j, c);
    }
  }
  return s_prev_hook ? s_prev_hook(c) : false;
}

bool snes_tasks_enable(const SnesTaskConfig *cfg) {
  if (!cfg || cfg->yield_count > SNES_TASKS_MAX_POINTS || cfg->exit_count > SNES_TASKS_MAX_POINTS)
    return false;
  if (!cofiber_thread_init()) {
    fprintf(stderr, "task_fibers: fibers indisponíveis nesta plataforma (%s)\n",
            cofiber_backend_name());
    return false;
  }
  s_cfg = *cfg;
  if (!s_cfg.fiber_stack) s_cfg.fiber_stack = 1u << 20;

  /* A tabela de despacho conta a profundidade de chamadas nativas para
   * cortar recursão; com fibers a contagem fica errada quando uma fiber
   * órfã é descartada no meio. As pilhas das fibers são grandes, então o
   * limite é desligado (o usuário ainda pode definir outro valor). */
  if (!getenv("SMK_RECOMP_MAXDEPTH")) {
#if defined(_WIN32)
    _putenv("SMK_RECOMP_MAXDEPTH=0");
#else
    setenv("SMK_RECOMP_MAXDEPTH", "0", 0);
#endif
  }

  int n = 0;
  for (int i = 0; i < s_cfg.yield_count; i++, n++) {
    s_points[n] = s_cfg.yield_points[i];
    filter_add(s_points[n]);
    func_table_register(s_points[n], s_stubs[n]);
  }
  for (int i = 0; i < s_cfg.exit_count; i++, n++) {
    s_points[n] = s_cfg.exit_points[i];
    filter_add(s_points[n]);
    func_table_register(s_points[n], s_stubs[n]);
  }

  filter_add(s_cfg.task_start_pc);

  s_prev_hook = g_cpuRecompHook;
  g_cpuRecompHook = task_hook;
  fprintf(stderr, "task_fibers: ligado (backend %s, %d yields, %d saídas)\n",
          cofiber_backend_name(), s_cfg.yield_count, s_cfg.exit_count);
  return true;
}

void snes_tasks_report(void) {
  fprintf(stderr,
          "task_fibers: %lu chamadas interceptadas (%lu aninhadas no interpretador), "
          "%lu fibers criadas (máx. %d vivas)\n"
          "task_fibers: yields: %lu do código nativo, %lu do interpretador, %lu retomadas, "
          "%lu saídas de tarefa\n"
          "task_fibers: descartadas: %lu no início da tarefa, %lu por yield sem a fiber, "
          "%lu substituídas; %lu yields fora de fiber; %lu entradas com M/X diferente\n",
          s_stats.hits, s_stats.direct_nested, s_stats.fibers_created, s_stats.live_max,
          s_stats.suspends_native, s_stats.suspends_interp, s_stats.resumes, s_stats.exits,
          s_stats.discards_start, s_stats.discards_yield, s_stats.discards_replaced,
          s_stats.outside_fiber, s_stats.mx_mismatch);
}

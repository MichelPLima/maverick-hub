/*
 * O kernel do PlayStation em alto nível: tabelas A0, B0 e C0, eventos,
 * tarefas, interrupções, controle e memory card. Não há imagem de BIOS.
 *
 * A RAM abaixo de 0x10000 é do kernel. As estruturas que os jogos olham
 * (tabela em 0x100, bloco do processo e blocos das tarefas) ficam lá, no
 * formato do original; o resto fica em PsxKernel.
 *
 * O kernel às vezes precisa chamar código do jogo (tratadores de interrupção,
 * eventos com função). Em vez de aninhar, ele põe em ra um endereço de
 * TRAP_* e guarda em PsxKernel o passo em que parou; quando o jogo volta para
 * esse endereço, psx_bios_exec continua dali.
 */
#include "psx.h"

#include <stdio.h>
#include <stdlib.h>

/* Estruturas do kernel na RAM. */
#define TOT 0x80000100u
#define PCB 0x80008000u
#define TCB0 0x80008100u
#define TCB_SIZE 0xC0u
#define TCB_COUNT 4
#define EXC_STACK 0x8000F000u

/* Endereços de volta. */
#define TRAP_CHAIN1 0x80001000u
#define TRAP_CHAIN2 0x80001010u
#define TRAP_EVENT 0x80001020u
#define TRAP_THREAD_END 0x80001030u
#define TRAP_HOOK_END 0x80001040u

/* As bibliotecas da Sony mexem direto no kernel: pegam os endereços das
 * rotinas nas tabelas B0 e C0 da RAM, escrevem por cima de trechos delas e
 * chamam as que ligam e desligam o controle, a uma distância fixa de
 * ChangeClearPad. As tabelas apontam para áreas sem uso, onde as escritas não
 * fazem mal, e as duas rotinas são reconhecidas pelo endereço. */
#define TABLE_C0 0x80000674u
#define TABLE_B0 0x80000874u
#define FAKE_CODE 0x80004000u
#define FAKE_CLEAR_PAD 0x80002000u
#define TRAP_PAD_ON (FAKE_CLEAR_PAD + 0x884u)
#define TRAP_PAD_OFF (FAKE_CLEAR_PAD + 0x894u)

enum { EV_DISABLED = 0x1000, EV_ENABLED = 0x2000, EV_READY = 0x4000, EV_CALLBACK = 0x1000 };
#define CLS_VBLANK 0xF2000003u /* contador 3: o vblank */
#define CLS_CARD_HW 0xF0000011u
#define CLS_CARD_SW 0xF4000001u
#define SPEC_INT 2u
#define SPEC_IOE 4u
#define SPEC_TIMEOUT 0x100u

#define CARD_DELAY 200000u
#define CARD_BLOCK 0x2000u

#define A0R p->r[4]
#define A1R p->r[5]
#define A2R p->r[6]
#define A3R p->r[7]
#define V0R p->r[2]

static uint32_t rd32(Psx *p, uint32_t a) { return psx_rd32(p, a, 0); }
static void wr32(Psx *p, uint32_t a, uint32_t v) { psx_wr32(p, a, v, 0); }
static uint8_t rd8(Psx *p, uint32_t a) { return (uint8_t)psx_rd8(p, a, 0); }
static void wr8(Psx *p, uint32_t a, uint32_t v) { psx_wr8(p, a, v, 0); }

static void guest_str(Psx *p, uint32_t a, char *out, size_t n) {
  size_t i = 0;
  while (i + 1 < n && (out[i] = (char)rd8(p, a + (uint32_t)i)) != 0) i++;
  out[i] = 0;
}
static void tty(Psx *p, const char *text) {
  if (p->host.tty) p->host.tty(text);
}

/* --- tarefas ------------------------------------------------------------------- */

/* Bloco da tarefa: +0 estado, +4 modo, +8 r0 a r31, +88 epc, hi, lo, sr, cause. */
static uint32_t current_tcb(Psx *p) { return rd32(p, PCB); }

static void context_save(Psx *p, uint32_t epc) {
  uint32_t t = current_tcb(p) + 8;
  for (uint32_t i = 0; i < 32; i++) wr32(p, t + i * 4, p->r[i]);
  wr32(p, t + 0x80, epc);
  wr32(p, t + 0x84, p->hi);
  wr32(p, t + 0x88, p->lo);
  wr32(p, t + 0x8C, p->sr);
  wr32(p, t + 0x90, psx_cop0_read(p, 13));
}
/* Volta para a tarefa atual (a do bloco do processo), com o sr de antes da
 * exceção. */
static void context_restore(Psx *p) {
  uint32_t t = current_tcb(p) + 8;
  for (uint32_t i = 1; i < 32; i++) p->r[i] = rd32(p, t + i * 4);
  p->pc = rd32(p, t + 0x80);
  p->hi = rd32(p, t + 0x84);
  p->lo = rd32(p, t + 0x88);
  p->sr = rd32(p, t + 0x8C);
  psx_cop0_rfe(p);
  p->k.in_exception = false;
}
static void sr_push(Psx *p) { p->sr = (p->sr & ~0x3Fu) | ((p->sr << 2) & 0x3Fu); }

static uint32_t tcb_of(uint32_t handle) {
  uint32_t i = handle & 0xFFFFu;
  return (handle >> 16) == 0xFF00u && i < TCB_COUNT ? TCB0 + i * TCB_SIZE : 0;
}
static uint32_t open_thread(Psx *p, uint32_t pc, uint32_t sp, uint32_t gp) {
  for (uint32_t i = 1; i < TCB_COUNT; i++) {
    uint32_t t = TCB0 + i * TCB_SIZE;
    if (rd32(p, t) != 0x1000u) continue;
    wr32(p, t, 0x4000u);
    wr32(p, t + 4, 0x1000u);
    for (uint32_t k = 0; k < 32; k++) wr32(p, t + 8 + k * 4, 0);
    wr32(p, t + 8 + 28 * 4, gp);
    wr32(p, t + 8 + 29 * 4, sp);
    wr32(p, t + 8 + 30 * 4, sp);
    wr32(p, t + 8 + 31 * 4, TRAP_THREAD_END);
    wr32(p, t + 0x88, pc);
    wr32(p, t + 0x94, 0x40000404u);
    return 0xFF000000u | i;
  }
  return 0xFFFFFFFFu;
}

/* --- eventos --------------------------------------------------------------------- */

static PsxKEvent *event_of(Psx *p, uint32_t h) {
  uint32_t i = h & 0xFFFFu;
  return (h >> 16) == 0xF100u && i < 64 && p->k.events[i].used ? &p->k.events[i] : NULL;
}

/* Entrega o evento guardado em deliver_*. true: chamou uma função do jogo e
 * volta em TRAP_EVENT. */
static bool deliver_step(Psx *p) {
  PsxKernel *k = &p->k;
  while (k->deliver_at < 64) {
    PsxKEvent *e = &k->events[k->deliver_at++];
    if (!e->used || e->cls != k->deliver_cls || e->spec != k->deliver_spec || e->status != EV_ENABLED) continue;
    if (e->mode == EV_CALLBACK && e->func) {
      p->r[31] = TRAP_EVENT;
      p->pc = e->func;
      return true;
    }
    e->status = EV_READY;
  }
  k->deliver_cls = 0;
  return false;
}
static bool deliver(Psx *p, uint32_t cls, uint32_t spec) {
  PsxKernel *k = &p->k;
  if (k->deliver_cls) { /* aviso de dentro de um aviso: só marca */
    for (int i = 0; i < 64; i++)
      if (k->events[i].used && k->events[i].cls == cls && k->events[i].spec == spec && k->events[i].status == EV_ENABLED)
        k->events[i].status = EV_READY;
    return false;
  }
  k->deliver_cls = cls;
  k->deliver_spec = spec;
  k->deliver_at = 0;
  return deliver_step(p);
}

static void card_event_later(Psx *p, uint32_t cls, uint32_t spec) {
  p->k.card_cls = cls;
  p->k.card_spec = spec;
  psx_event_set(p, PSX_EV_CARD, p->cycles + CARD_DELAY);
}
/* O aviso do cartão entra como a interrupção do controle. Como na BIOS, ela
 * fica liberada só enquanto o cartão trabalha: o jogo não mexe na máscara. */
void psx_bios_card_event(Psx *p) {
  p->imask |= PSX_IRQ_SIO;
  psx_irq_raise(p, PSX_IRQ_SIO);
}

/* --- controle ---------------------------------------------------------------------- */

static void pad_update(Psx *p) {
  PsxKernel *k = &p->k;
  if (!k->pad_on) return;
  for (int i = 0; i < 2; i++) {
    uint32_t b = k->pad_buf[i];
    if (!b) continue;
    if (i == 1) { /* só há um controle */
      wr8(p, b, 0xFF);
      continue;
    }
    wr8(p, b, 0);
    wr8(p, b + 1, 0x41);
    wr8(p, b + 2, ~p->buttons[i] & 0xFFu);
    wr8(p, b + 3, (~p->buttons[i] >> 8) & 0xFFu);
  }
  if (k->pad_word) {
    uint32_t v = (uint32_t)~p->buttons[0] & 0xFFFFu;
    wr32(p, k->pad_word, 0xFFFF0000u | ((v & 0xFFu) << 8) | (v >> 8));
  }
}

/* --- interrupções -------------------------------------------------------------------- */

enum { PH_CHAIN, PH_KERNEL, PH_HOOK };

static void call_guest(Psx *p, uint32_t fn, uint32_t trap) {
  p->r[31] = trap;
  p->pc = fn;
}

/* Continua o tratamento até chamar código do jogo ou voltar da exceção. */
static void irq_continue(Psx *p) {
  PsxKernel *k = &p->k;
  for (;;) {
    if (k->phase == PH_CHAIN) {
      if (!k->chain_el) {
        if (k->chain_pri == 4) {
          k->phase = PH_KERNEL;
          continue;
        }
        k->chain_el = k->int_chain[k->chain_pri++];
        continue;
      }
      uint32_t f1 = rd32(p, k->chain_el + 8);
      if (!f1) {
        k->chain_el = rd32(p, k->chain_el);
        continue;
      }
      call_guest(p, f1, TRAP_CHAIN1);
      return;
    }
    if (k->phase == PH_KERNEL) {
      uint32_t todo = k->irq_todo;
      if (todo & PSX_IRQ_VBLANK) {
        k->irq_todo &= ~PSX_IRQ_VBLANK;
        pad_update(p);
        if ((k->pad_on && k->clear_pad) || k->clear_rcnt[3]) p->istat &= ~PSX_IRQ_VBLANK;
        if (deliver(p, CLS_VBLANK, SPEC_INT)) return;
        continue;
      }
      uint32_t tm = (todo >> 4) & 7;
      if (tm) {
        uint32_t n = (tm & 1) ? 0 : (tm & 2) ? 1 : 2;
        k->irq_todo &= ~(PSX_IRQ_TMR0 << n);
        if (k->clear_rcnt[n]) p->istat &= ~(PSX_IRQ_TMR0 << n);
        if (deliver(p, 0xF2000000u + n, SPEC_INT)) return;
        continue;
      }
      if (todo & PSX_IRQ_SIO) {
        k->irq_todo &= ~PSX_IRQ_SIO;
        p->istat &= ~PSX_IRQ_SIO;
        if (k->card_cls) {
          uint32_t cls = k->card_cls;
          k->card_cls = 0;
          p->imask &= ~PSX_IRQ_SIO;
          if (deliver(p, cls, k->card_spec)) return;
        }
        continue;
      }
      k->phase = PH_HOOK;
      continue;
    }
    if (k->hook_buf) { /* HookEntryInt: volta por um setjmp do jogo */
      uint32_t b = k->hook_buf;
      p->r[31] = TRAP_HOOK_END;
      p->r[29] = rd32(p, b + 4);
      p->r[30] = rd32(p, b + 8);
      for (uint32_t i = 0; i < 8; i++) p->r[16 + i] = rd32(p, b + 12 + i * 4);
      p->r[28] = rd32(p, b + 44);
      p->r[2] = 1;
      p->pc = rd32(p, b);
      return;
    }
    context_restore(p);
    return;
  }
}

void psx_bios_interrupt(Psx *p) {
  PsxKernel *k = &p->k;
  if (p->host.log_irq) psx_log(p, "irq %03X em %08X", p->istat & p->imask, p->pc);
  sr_push(p); /* guardado já empilhado, para a volta desempilhar */
  context_save(p, p->pc);
  p->cause &= ~0x7Cu;
  p->epc = p->pc;
  k->in_exception = true;
  k->irq_todo = p->istat & p->imask;
  k->phase = PH_CHAIN;
  k->chain_pri = 0;
  k->chain_el = 0;
  p->r[29] = EXC_STACK;
  p->cycles += 200;
  irq_continue(p);
}

/* --- memory card ----------------------------------------------------------------------- */

static void card_frame_sum(uint8_t *f) {
  uint8_t x = 0;
  for (int i = 0; i < 127; i++) x ^= f[i];
  f[127] = x;
}
void psx_card_format(uint8_t *card) {
  memset(card, 0, PSX_CARD_SIZE);
  card[0] = 'M';
  card[1] = 'C';
  card_frame_sum(card);
  for (int i = 1; i < 16; i++) {
    uint8_t *f = card + i * 128;
    f[0] = 0xA0;
    f[8] = f[9] = 0xFF;
    card_frame_sum(f);
  }
  for (int i = 16; i < 36; i++) { /* lista de setores ruins: nenhum */
    uint8_t *f = card + i * 128;
    memset(f, 0xFF, 4);
    f[8] = f[9] = 0xFF;
    card_frame_sum(f);
  }
  memcpy(card + 63 * 128, card, 128);
}
static void card_saved(Psx *p, int slot) {
  if (p->host.card_changed) p->host.card_changed(slot);
}
static uint8_t *card_dir(Psx *p, int slot, int block) { return p->card[slot] + block * 128; }
static uint32_t dir_size(const uint8_t *f) {
  return f[4] | ((uint32_t)f[5] << 8) | ((uint32_t)f[6] << 16) | ((uint32_t)f[7] << 24);
}
static int dir_next(const uint8_t *f) {
  uint32_t n = f[8] | ((uint32_t)f[9] << 8);
  return n < 15 ? (int)n + 1 : 0;
}
/* "bu00:NOME" -> cartão; name recebe o que vem depois. -1: outro aparelho. */
static int card_path(const char *path, const char **name) {
  if (path[0] != 'b' || path[1] != 'u') return -1;
  const char *c = strchr(path, ':');
  *name = c ? c + 1 : "";
  return path[2] == '1' ? 1 : 0;
}
static bool name_match(const char *pat, const char *name) {
  for (; *pat; pat++, name++) {
    if (*pat == '*') return true;
    if (!*name || (*pat != '?' && *pat != *name)) return false;
  }
  return !*name;
}
static int card_find(Psx *p, int slot, const char *name) {
  for (int i = 1; i < 16; i++) {
    uint8_t *f = card_dir(p, slot, i);
    if (f[0] == 0x51 && name_match(name, (const char *)f + 10)) return i;
  }
  return 0;
}
static bool card_create(Psx *p, int slot, const char *name, uint32_t blocks) {
  int list[15];
  uint32_t n = 0;
  if (!blocks) blocks = 1;
  for (int i = 1; i < 16 && n < blocks; i++)
    if ((card_dir(p, slot, i)[0] & 0xF0) == 0xA0) list[n++] = i;
  if (n < blocks) return false;
  for (uint32_t i = 0; i < blocks; i++) {
    uint8_t *f = card_dir(p, slot, list[i]);
    memset(f, 0, 128);
    f[0] = i == 0 ? 0x51 : i + 1 == blocks ? 0x53 : 0x52;
    if (i == 0) {
      uint32_t size = blocks * CARD_BLOCK;
      f[4] = (uint8_t)size;
      f[5] = (uint8_t)(size >> 8);
      f[6] = (uint8_t)(size >> 16);
      snprintf((char *)f + 10, 21, "%s", name);
    }
    uint32_t next = i + 1 < blocks ? (uint32_t)list[i + 1] - 1 : 0xFFFFu;
    f[8] = (uint8_t)next;
    f[9] = (uint8_t)(next >> 8);
    card_frame_sum(f);
  }
  card_saved(p, slot);
  return true;
}
static bool card_delete(Psx *p, int slot, const char *name) {
  int b = card_find(p, slot, name);
  if (!b) return false;
  while (b) {
    uint8_t *f = card_dir(p, slot, b);
    int next = dir_next(f);
    f[0] = (uint8_t)(0xA0 | (f[0] & 15));
    card_frame_sum(f);
    b = next;
  }
  card_saved(p, slot);
  return true;
}
/* Byte pos do arquivo que começa no bloco first. */
static uint8_t *card_byte(Psx *p, int slot, int first, uint32_t pos) {
  int b = first;
  for (uint32_t i = pos / CARD_BLOCK; i && b; i--) b = dir_next(card_dir(p, slot, b));
  return b ? p->card[slot] + (uint32_t)b * CARD_BLOCK + pos % CARD_BLOCK : NULL;
}

static uint32_t file_open(Psx *p, uint32_t path, uint32_t mode) {
  char text[64];
  const char *name;
  guest_str(p, path, text, sizeof(text));
  int slot = card_path(text, &name);
  if (slot < 0) {
    psx_log(p, "open(%s): aparelho desconhecido", text);
    return 0xFFFFFFFFu;
  }
  if (!p->card_present[slot]) return 0xFFFFFFFFu;
  int first = card_find(p, slot, name);
  if (mode & 0x200u) {
    if (first || !card_create(p, slot, name, mode >> 16)) return 0xFFFFFFFFu;
    first = card_find(p, slot, name);
  }
  if (!first) return 0xFFFFFFFFu;
  for (uint32_t i = 2; i < 16; i++) {
    PsxKFile *f = &p->k.files[i];
    if (f->used) continue;
    f->used = true;
    f->slot = (uint8_t)slot;
    f->first = (uint8_t)first;
    f->mode = mode;
    f->pos = 0;
    f->size = dir_size(card_dir(p, slot, first));
    return i;
  }
  return 0xFFFFFFFFu;
}
static PsxKFile *file_of(Psx *p, uint32_t fd) { return fd >= 2 && fd < 16 && p->k.files[fd].used ? &p->k.files[fd] : NULL; }

static uint32_t file_rw(Psx *p, uint32_t fd, uint32_t addr, uint32_t n, bool write) {
  PsxKFile *f = file_of(p, fd);
  if (!f) {
    if (write && fd == 1) {
      for (uint32_t i = 0; i < n; i++) {
        char c[2] = {(char)rd8(p, addr + i), 0};
        tty(p, c);
      }
      return n;
    }
    return 0xFFFFFFFFu;
  }
  uint32_t done = 0;
  while (done < n && f->pos < f->size) {
    uint8_t *b = card_byte(p, f->slot, f->first, f->pos);
    if (!b) break;
    if (write) *b = rd8(p, addr + done);
    else wr8(p, addr + done, *b);
    f->pos++;
    done++;
  }
  if (write && done) card_saved(p, f->slot);
  if (f->mode & 0x8000u) { /* assíncrono: o fim chega por evento */
    card_event_later(p, CLS_CARD_SW, SPEC_IOE);
    return 0;
  }
  return done;
}

static uint32_t dir_entry(Psx *p, uint32_t out) {
  PsxKernel *k = &p->k;
  for (int i = (int)k->find_pos + 1; i < 16; i++) {
    uint8_t *f = card_dir(p, (int)k->find_slot, i);
    if (f[0] != 0x51 || !name_match((const char *)k->find_name, (const char *)f + 10)) continue;
    k->find_pos = (uint32_t)i;
    for (uint32_t j = 0; j < 20; j++) wr8(p, out + j, f[10 + j]);
    wr32(p, out + 20, f[0]);
    wr32(p, out + 24, dir_size(f));
    wr32(p, out + 28, 0);
    wr32(p, out + 32, (uint32_t)i);
    return out;
  }
  k->find_pos = 15;
  return 0;
}
static uint32_t first_file(Psx *p, uint32_t path, uint32_t out) {
  char text[64];
  const char *name;
  guest_str(p, path, text, sizeof(text));
  int slot = card_path(text, &name);
  if (slot < 0 || !p->card_present[slot]) return 0;
  p->k.find_slot = (uint32_t)slot;
  p->k.find_pos = 0;
  snprintf((char *)p->k.find_name, sizeof(p->k.find_name), "%s", *name ? name : "*");
  return dir_entry(p, out);
}

static uint32_t card_sector(Psx *p, uint32_t chan, uint32_t sector, uint32_t buf, bool write) {
  int slot = (int)(chan >> 4) & 1;
  bool ok = p->card_present[slot] && sector < 1024;
  if (ok && buf) {
    uint8_t *c = p->card[slot] + sector * 128;
    for (uint32_t i = 0; i < 128; i++) {
      if (write) c[i] = rd8(p, buf + i);
      else wr8(p, buf + i, c[i]);
    }
    if (write) card_saved(p, slot);
  }
  card_event_later(p, CLS_CARD_HW, ok ? SPEC_IOE : SPEC_TIMEOUT);
  return 1;
}

/* --- texto ---------------------------------------------------------------------------------- */

static void guest_printf(Psx *p) {
  char fmt[512], out[1024];
  size_t n = 0;
  uint32_t arg = 1;
  guest_str(p, A0R, fmt, sizeof(fmt));
#define NEXT() (arg < 4 ? p->r[4 + arg] : rd32(p, p->r[29] + 16 + 4 * (arg - 4)))
  for (const char *c = fmt; *c && n + 1 < sizeof(out); c++) {
    if (*c != '%') {
      out[n++] = *c;
      continue;
    }
    char spec[16] = "%", piece[300];
    size_t s = 1;
    c++;
    while (*c && strchr("-+ #0123456789.", *c) && s < 12) spec[s++] = *c++;
    while (*c == 'l' || *c == 'h') c++;
    if (!*c) break;
    piece[0] = 0;
    spec[s] = *c == 'i' ? 'd' : *c;
    spec[s + 1] = 0;
    if (strchr("diuxXoc", *c)) {
      snprintf(piece, sizeof(piece), spec, NEXT());
      arg++;
    } else if (*c == 's') {
      char text[256];
      guest_str(p, NEXT(), text, sizeof(text));
      arg++;
      snprintf(piece, sizeof(piece), spec, text);
    } else if (*c == '%') {
      snprintf(piece, sizeof(piece), "%%");
    }
    n += (size_t)snprintf(out + n, sizeof(out) - n, "%s", piece);
    if (n >= sizeof(out)) n = sizeof(out) - 1;
  }
#undef NEXT
  out[n] = 0;
  tty(p, out);
}

/* --- chamadas ---------------------------------------------------------------------------------- */

static void unknown(Psx *p, uint32_t table, uint32_t fn) {
  psx_log(p, "kernel: %02X:%02X nao implementada (%08X %08X %08X, ra %08X)", table, fn, A0R, A1R, A2R, p->r[31]);
  V0R = 0;
}

static void call_a0(Psx *p, uint32_t fn) {
  uint32_t i, n;
  switch (fn) {
    case 0x13: /* setjmp */
      wr32(p, A0R, p->r[31]);
      wr32(p, A0R + 4, p->r[29]);
      wr32(p, A0R + 8, p->r[30]);
      for (i = 0; i < 8; i++) wr32(p, A0R + 12 + i * 4, p->r[16 + i]);
      wr32(p, A0R + 44, p->r[28]);
      V0R = 0;
      break;
    case 0x14: { /* longjmp */
      uint32_t b = A0R, v = A1R;
      p->r[31] = rd32(p, b);
      p->r[29] = rd32(p, b + 4);
      p->r[30] = rd32(p, b + 8);
      for (i = 0; i < 8; i++) p->r[16 + i] = rd32(p, b + 12 + i * 4);
      p->r[28] = rd32(p, b + 44);
      V0R = v;
      break;
    }
    case 0x17: /* strcmp */
    case 0x18: /* strncmp */
      n = fn == 0x18 ? A2R : 0xFFFFFFFFu;
      V0R = 0;
      for (i = 0; i < n; i++) {
        int a = (int8_t)rd8(p, A0R + i), b = (int8_t)rd8(p, A1R + i);
        if (a != b) {
          V0R = (uint32_t)(a - b);
          break;
        }
        if (!a) break;
      }
      break;
    case 0x19: /* strcpy */
      i = 0;
      do wr8(p, A0R + i, rd8(p, A1R + i));
      while (rd8(p, A1R + i++));
      p->cycles += i * 8;
      V0R = A0R;
      break;
    case 0x1B: /* strlen */
      for (i = 0; rd8(p, A0R + i); i++) {}
      V0R = i;
      break;
    case 0x28: /* bzero */
      for (i = 0; i < A1R; i++) wr8(p, A0R + i, 0);
      p->cycles += A1R * 4;
      V0R = A0R;
      break;
    case 0x2A: /* memcpy */
      n = A0R && (int32_t)A2R > 0 ? A2R : 0;
      for (i = 0; i < n; i++) wr8(p, A0R + i, rd8(p, A1R + i));
      p->cycles += n * 8;
      V0R = A0R;
      break;
    case 0x2B: /* memset */
      n = A0R && (int32_t)A2R > 0 ? A2R : 0;
      for (i = 0; i < n; i++) wr8(p, A0R + i, A1R);
      p->cycles += n * 4;
      V0R = A0R;
      break;
    case 0x2F: /* rand */
      p->k.rand_seed = p->k.rand_seed * 0x41C64E6Du + 0x3039u;
      V0R = (p->k.rand_seed >> 16) & 0x7FFFu;
      break;
    case 0x30: p->k.rand_seed = A0R; break;
    case 0x39: /* InitHeap */
      p->k.heap_base = A0R;
      p->k.heap_size = A1R;
      break;
    case 0x3C: { /* putchar */
      char c[2] = {(char)A0R, 0};
      tty(p, c);
      break;
    }
    case 0x3E: { /* puts */
      char text[512];
      guest_str(p, A0R, text, sizeof(text));
      tty(p, text);
      break;
    }
    case 0x3F: guest_printf(p); break;
    case 0x44: /* FlushCache */
      if (p->host.code_changed) p->host.code_changed(p, 0, 0);
      break;
    case 0x49: psx_gpu_gp0(p, A0R); break;
    case 0x70: V0R = 0; break; /* _bu_init */
    case 0x71: V0R = 1; break; /* _96_init */
    case 0x56:
    case 0x72: V0R = 0; break; /* _96_remove */
    case 0xA1: psx_log(p, "SystemErrorBootOrDiskFailure"); break;
    case 0xAB:                 /* _card_info */
    case 0xAC: {               /* _card_load */
      bool ok = p->card_present[(A0R >> 4) & 1];
      card_event_later(p, CLS_CARD_SW, ok ? SPEC_IOE : SPEC_TIMEOUT);
      V0R = 1;
      break;
    }
    default: unknown(p, 0xA0, fn); break;
  }
}

/* true: já escolheu o próximo pc. */
static bool call_b0(Psx *p, uint32_t fn) {
  PsxKernel *k = &p->k;
  PsxKEvent *e;
  char text[64];
  const char *name;
  switch (fn) {
    case 0x07: /* DeliverEvent */
      if (k->deliver_cls) {
        deliver(p, A0R, A1R);
        break;
      }
      k->deliver_ra = p->r[31];
      if (deliver(p, A0R, A1R)) return true;
      k->deliver_ra = 0;
      break;
    case 0x08: { /* OpenEvent */
      uint32_t i = 0;
      while (i < 64 && k->events[i].used) i++;
      V0R = 0xFFFFFFFFu;
      if (i == 64) break;
      e = &k->events[i];
      e->used = true;
      e->cls = A0R;
      e->spec = A1R;
      e->mode = A2R;
      e->func = A3R;
      e->status = EV_DISABLED;
      V0R = 0xF1000000u | i;
      break;
    }
    case 0x09: /* CloseEvent */
      if ((e = event_of(p, A0R)) != NULL) e->used = false;
      V0R = 1;
      break;
    case 0x0A: /* WaitEvent */
      e = event_of(p, A0R);
      if (!e || e->status == EV_DISABLED) {
        V0R = 0;
        break;
      }
      if (e->status == EV_READY) {
        e->status = EV_ENABLED;
        V0R = 1;
        break;
      }
      /* Repete a chamada depois do próximo acontecimento. */
      if (p->next_event > p->cycles) p->cycles = p->next_event;
      return true;
    case 0x0B: /* TestEvent */
      e = event_of(p, A0R);
      V0R = e && e->status == EV_READY;
      if (V0R) e->status = EV_ENABLED;
      break;
    case 0x0C: /* EnableEvent */
      if ((e = event_of(p, A0R)) != NULL) e->status = EV_ENABLED;
      V0R = 1;
      break;
    case 0x0D: /* DisableEvent */
      if ((e = event_of(p, A0R)) != NULL) e->status = EV_DISABLED;
      V0R = 1;
      break;
    case 0x0E: V0R = open_thread(p, A0R, A1R, A2R); break;
    case 0x0F: { /* CloseTh */
      uint32_t t = tcb_of(A0R);
      if (t) wr32(p, t, 0x1000u);
      V0R = 1;
      break;
    }
    case 0x10: { /* ChangeTh */
      uint32_t t = tcb_of(A0R);
      if (!t || rd32(p, t) != 0x4000u) {
        V0R = 0;
        break;
      }
      V0R = 1;
      sr_push(p);
      context_save(p, p->r[31]);
      wr32(p, PCB, t);
      context_restore(p);
      return true;
    }
    case 0x12: /* InitPad */
      k->pad_buf[0] = A0R;
      k->pad_len[0] = A1R;
      k->pad_buf[1] = A2R;
      k->pad_len[1] = A3R;
      k->pad_word = 0;
      for (uint32_t i = 0; i < A1R && A0R; i++) wr8(p, A0R + i, 0);
      for (uint32_t i = 0; i < A3R && A2R; i++) wr8(p, A2R + i, 0);
      V0R = 1;
      break;
    case 0x13: /* StartPad */
      k->pad_on = true;
      p->imask |= PSX_IRQ_VBLANK;
      p->next_event = 0;
      V0R = 1;
      break;
    case 0x14: /* StopPad */
      k->pad_on = false;
      V0R = 1;
      break;
    case 0x15: /* PAD_init */
      k->pad_word = A1R;
      k->pad_on = true;
      p->imask |= PSX_IRQ_VBLANK;
      p->next_event = 0;
      V0R = 2;
      break;
    case 0x16: /* PAD_dr */
      V0R = k->pad_word ? rd32(p, k->pad_word) : 0xFFFFFFFFu;
      break;
    case 0x17: /* ReturnFromException */
      context_restore(p);
      return true;
    case 0x18: k->hook_buf = 0; break;
    case 0x19: k->hook_buf = A0R; break;
    case 0x20: V0R = 0; break; /* UnDeliverEvent */
    case 0x32: V0R = file_open(p, A0R, A1R); break;
    case 0x33: { /* lseek */
      PsxKFile *f = file_of(p, A0R);
      V0R = 0xFFFFFFFFu;
      if (f) V0R = f->pos = A2R == 1 ? f->pos + A1R : A1R;
      break;
    }
    case 0x34: V0R = file_rw(p, A0R, A1R, A2R, false); break;
    case 0x35: V0R = file_rw(p, A0R, A1R, A2R, true); break;
    case 0x36: { /* close */
      PsxKFile *f = file_of(p, A0R);
      if (f) f->used = false;
      V0R = f ? A0R : 0xFFFFFFFFu;
      break;
    }
    case 0x3C:
    case 0x3D: {
      char c[2] = {(char)A0R, 0};
      if (fn == 0x3D) tty(p, c);
      break;
    }
    case 0x3F: /* puts */
      guest_str(p, A0R, text, sizeof(text));
      tty(p, text);
      break;
    case 0x41: { /* format */
      guest_str(p, A0R, text, sizeof(text));
      int slot = card_path(text, &name);
      V0R = slot >= 0 && p->card_present[slot];
      if (V0R) {
        psx_card_format(p->card[slot]);
        card_saved(p, slot);
      }
      break;
    }
    case 0x42: V0R = first_file(p, A0R, A1R); break;
    case 0x43: V0R = dir_entry(p, A0R); break;
    case 0x45: { /* erase */
      guest_str(p, A0R, text, sizeof(text));
      int slot = card_path(text, &name);
      V0R = slot >= 0 && p->card_present[slot] && card_delete(p, slot, name);
      break;
    }
    case 0x4A: case 0x4B: case 0x4C: V0R = 1; break; /* InitCARD, StartCARD, StopCARD */
    case 0x4E: V0R = card_sector(p, A0R, A1R, A2R, true); break;
    case 0x4F: V0R = card_sector(p, A0R, A1R, A2R, false); break;
    case 0x50: V0R = 1; break; /* _new_card */
    case 0x56: V0R = TABLE_C0; break;
    case 0x57: V0R = TABLE_B0; break;
    case 0x58: V0R = 0; break;
    case 0x5B: { /* ChangeClearPad */
      V0R = k->clear_pad;
      k->clear_pad = A0R != 0;
      break;
    }
    case 0x5C: V0R = 1; break; /* _card_status: pronto */
    case 0x5D: V0R = 1; break; /* _card_wait */
    default: unknown(p, 0xB0, fn); break;
  }
  return false;
}

static void call_c0(Psx *p, uint32_t fn) {
  PsxKernel *k = &p->k;
  switch (fn) {
    case 0x02: { /* SysEnqIntRP */
      uint32_t pri = A0R & 3;
      wr32(p, A1R, k->int_chain[pri]);
      k->int_chain[pri] = A1R;
      V0R = 0;
      break;
    }
    case 0x03: { /* SysDeqIntRP */
      uint32_t pri = A0R & 3, prev = 0, cur = k->int_chain[pri];
      for (int guard = 0; cur && cur != A1R && guard < 64; guard++) {
        prev = cur;
        cur = rd32(p, cur);
      }
      if (cur == A1R && cur) {
        if (prev) wr32(p, prev, rd32(p, cur));
        else k->int_chain[pri] = rd32(p, cur);
      }
      V0R = 0;
      break;
    }
    case 0x07: case 0x08: case 0x12: case 0x1C: V0R = 0; break; /* preparação do kernel */
    case 0x0A: { /* ChangeClearRCnt */
      uint32_t n = A0R & 3;
      V0R = k->clear_rcnt[n];
      k->clear_rcnt[n] = A1R;
      break;
    }
    default: unknown(p, 0xC0, fn); break;
  }
}

void psx_bios_exec(Psx *p) {
  PsxKernel *k = &p->k;
  uint32_t f = p->pc & 0x1FFFFFFFu, fn = p->r[9] & 0xFFu;
  p->cycles += 40;
  switch (f) {
    case 0xA0: case 0xB0: case 0xC0:
      if (p->host.log_bios && !(f == 0xB0 && (fn == 0x0B || fn == 0x10 || fn == 0x17)))
        psx_log(p, "kernel: %02X:%02X %08X %08X %08X %08X ra %08X", f, fn, A0R, A1R, A2R, A3R, p->r[31]);
      if (f == 0xA0) call_a0(p, fn);
      else if (f == 0xC0) call_c0(p, fn);
      else if (call_b0(p, fn)) return;
      p->pc = p->r[31];
      return;
    case TRAP_CHAIN1 & 0x1FFFFFFFu: {
      uint32_t f2 = rd32(p, k->chain_el + 4), v = V0R;
      if (v && f2) {
        A0R = v;
        call_guest(p, f2, TRAP_CHAIN2);
        return;
      }
      k->chain_el = rd32(p, k->chain_el);
      irq_continue(p);
      return;
    }
    case TRAP_CHAIN2 & 0x1FFFFFFFu:
      k->chain_el = rd32(p, k->chain_el);
      irq_continue(p);
      return;
    case TRAP_EVENT & 0x1FFFFFFFu:
      if (deliver_step(p)) return;
      if (k->deliver_ra) {
        p->pc = p->r[31] = k->deliver_ra;
        k->deliver_ra = 0;
        return;
      }
      irq_continue(p);
      return;
    case TRAP_PAD_ON & 0x1FFFFFFFu:
    case TRAP_PAD_OFF & 0x1FFFFFFFu:
      k->pad_on = f == (TRAP_PAD_ON & 0x1FFFFFFFu);
      p->pc = p->r[31];
      return;
    case TRAP_HOOK_END & 0x1FFFFFFFu: context_restore(p); return;
    case TRAP_THREAD_END & 0x1FFFFFFFu: /* a tarefa acabou: segue a principal */
      wr32(p, current_tcb(p), 0x1000u);
      wr32(p, PCB, TCB0);
      context_restore(p);
      return;
    default:
      psx_log(p, "execucao perdida em %08X (ra %08X, sp %08X)", p->pc, p->r[31], p->r[29]);
      p->pc = TRAP_HOOK_END + 0x100u; /* para num lugar só */
      p->cycles = p->frame_start + PSX_FRAME_CYCLES;
      return;
  }
}

void psx_bios_reset(Psx *p) {
  memset(&p->k, 0, sizeof(p->k));
  p->k.rand_seed = 1;
  p->k.clear_pad = true;
  for (int i = 0; i < 4; i++) p->k.clear_rcnt[i] = 1;
  wr32(p, TOT + 8, PCB);
  wr32(p, TOT + 12, 4);
  wr32(p, TOT + 16, TCB0);
  wr32(p, TOT + 20, TCB_COUNT * TCB_SIZE);
  for (uint32_t i = 0; i < TCB_COUNT; i++) {
    wr32(p, TCB0 + i * TCB_SIZE, i ? 0x1000u : 0x4000u);
    wr32(p, TCB0 + i * TCB_SIZE + 4, 0x1000u);
  }
  wr32(p, PCB, TCB0);
  for (uint32_t i = 0; i < 0x20; i++) wr32(p, TABLE_C0 + i * 4, FAKE_CODE);
  for (uint32_t i = 0; i < 0x5E; i++) wr32(p, TABLE_B0 + i * 4, i == 0x5B ? FAKE_CLEAR_PAD : FAKE_CODE);
  p->sr = 0x40000401u; /* interrupções e GTE ligados */
}

/* Relógio aos saltos do fork do LakeSnes (backends/snes/lakesnes/snes.c) contra
 * o original, de 2 em 2 ciclos: dois consoles recebem os mesmos comandos e têm
 * que ficar iguais depois de cada um, até o último bit do contador do APU. */
#include <string.h>

#include "../core/test_main.h"
#include "snes.h"
#include "snes_clock.h"

#define STEPS 3000000

static uint32_t s_seed = 1;
static uint32_t rnd(void) {
  s_seed = s_seed * 1664525u + 1013904223u;
  return s_seed >> 8;
}

static bool same(const Snes *a, const Snes *b) {
  return a->hPos == b->hPos && a->vPos == b->vPos && a->frames == b->frames && a->cycles == b->cycles &&
         memcmp(&a->apuCatchupCycles, &b->apuCatchupCycles, sizeof(double)) == 0 && a->irqCondition == b->irqCondition &&
         a->inIrq == b->inIrq && a->inNmi == b->inNmi && a->inVblank == b->inVblank && a->autoJoyTimer == b->autoJoyTimer &&
         a->cpu->irqWanted == b->cpu->irqWanted && a->cpu->nmiWanted == b->cpu->nmiWanted &&
         a->dma->hdmaInitRequested == b->dma->hdmaInitRequested && a->dma->hdmaRunRequested == b->dma->hdmaRunRequested &&
         a->ppu->evenFrame == b->ppu->evenFrame && a->apu->cycles == b->apu->cycles;
}

/* Um comando qualquer do jogo que mexe com o relógio. */
static void command(Snes *snes, uint32_t kind, uint32_t value) {
  switch (kind) {
    case 0: snes_write(snes, 0x4200, (uint8_t)(value & 0xb1)); break;         /* NMI, IRQ e controles */
    case 1: snes_write(snes, 0x4207, (uint8_t)value); break;                  /* coluna do IRQ */
    case 2: snes_write(snes, 0x4208, (uint8_t)((value & 7) == 0)); break;
    case 3: snes_write(snes, 0x4209, (uint8_t)value); break;                  /* linha do IRQ */
    case 4: snes_write(snes, 0x420a, (uint8_t)((value & 7) == 0)); break;
    case 5: snes_read(snes, 0x4211); break;                                   /* o jogo atende o IRQ */
    case 6: snes_read(snes, 0x4210); break;
    case 7: snes_read(snes, 0x2140); break;                                   /* o APU alcança a CPU */
    case 8: snes->dma->hdmaRunRequested = snes->dma->hdmaInitRequested = false; break;
    case 9: snes->ppu->frameInterlace = (value & 7) == 0; break;              /* quadro de 263 linhas */
    case 10: snes_syncCycles(snes, value & 1, 8); break;
    case 11: snes_runCycles(snes, (int)(value % 3000)); break;
    default: break;
  }
}

int main(void) {
  static const int access[] = {6, 6, 6, 8, 8, 8, 12};
  Snes *slow = snes_init(), *fast = snes_init();
  snes_reset(slow, true);
  snes_reset(fast, true);
  int irqs = 0;
  bool irq = false;
  for (int i = 0; i < STEPS; i++) {
    uint32_t kind = rnd() % 400, value = rnd();
    int cycles = access[rnd() % 7];
    for (int k = 0; k < 2; k++) {
      Snes *snes = k ? fast : slow;
      snes_clock_set_fast(k == 1);
      command(snes, kind, value);
      snes_runCycles(snes, cycles);
    }
    irqs += fast->inIrq && !irq;
    irq = fast->inIrq;
    if (!same(slow, fast)) {
      printf("passo %d: linha %d coluna %d, no salto linha %d coluna %d\n", i, slow->vPos, slow->hPos, fast->vPos, fast->hPos);
      CHECK(!"o relógio aos saltos saiu diferente do original");
      break;
    }
  }
  CHECK(fast->frames > 60);
  CHECK(irqs > 500);
  printf("%u quadros, %d IRQs\n", fast->frames, irqs);
  snes_free(slow);
  snes_free(fast);
  return TEST_RESULT();
}

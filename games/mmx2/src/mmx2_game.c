/*
 * Mega Man X2: o módulo do jogo para o programa do hub
 * (backends/snes/app/snes_game.h). O chip Cx4 do cartucho fica em
 * backends/snes/cx4.
 */
#include "mmx2_game.h"

#include <stdio.h>

#include "frame_compare.h"
#include "mmx_msu.h"

/* Texto do games/mmx2/config/rom.toml, embutido pelo CMake (k_mmx2_rom_toml). */
#include "mmx2_rom_toml.h"

#ifdef MMX2_HAS_GEN
SNES_GEN_DECLARE(mmx2, k_gen);
#endif

/* --- comparador por quadro ------------------------------------------------- */

static unsigned long g_irq_timing_frames, g_slot6_timing_frames, g_nmi_flag_frames, g_nmi_count_frames;

static void compare_report(void) {
  fprintf(stderr, "mmx2: ignorados por temporização: $09D0 (cadeia de IRQ) em %lu quadros, "
          "slot 6 em %lu quadros, $09CE/$A0 (fim do laço do escalonador) em %lu quadros, "
          "$09CF (NMI na virada do quadro) em %lu quadros\n",
          g_irq_timing_frames, g_slot6_timing_frames, g_nmi_flag_frames, g_nmi_count_frames);
}

/* Comparador por quadro: o que não importa no fim de um quadro do X2
 * (ver docs/context/mmx2-motor.md). */
static void mark_dead_stacks(const uint8_t *wram, uint8_t *ignore) {
  /* Pilha do escalonador e das tarefas: o que fica abaixo do S é lixo de
   * interrupções e chamadas antigas, e depende de quando o NMI caiu. */
  for (int slot = 0; slot < 7; slot++) {
    const uint8_t *t = wram + 0x30 + slot * 0x10;
    uint16_t top = (uint16_t)(t[6] | (t[7] << 8)); /* $36,x: topo */
    uint16_t base = (uint16_t)(top - 0x3F);
    uint16_t live = (uint16_t)(t[4] | (t[5] << 8)); /* $34,x: S salvo */
    uint16_t last_dead = t[0] == 2 && live >= base && live <= top ? live : top;
    if (top >= 0x013F && top <= 0x02BF) snes_compare_mark(ignore, 0x7E0000u + base, 0x7E0000u + last_dead);
  }
  snes_compare_mark(ignore, 0x7E02C0, 0x7E02FF); /* pilha do escalonador */
}

static void compare_mask(const uint8_t *rom, const uint8_t *rec, const uint8_t *before,
                              uint8_t *ignore) {
  mark_dead_stacks(rom, ignore);
  mark_dead_stacks(rec, ignore);
  /* $09D0: a cadeia de IRQ da tela terminou. Uma rotina nativa roda de uma
   * vez e a IRQ só é atendida quando ela volta; se demorar mais que o
   * intervalo entre duas IRQs, uma se perde e o NMI pula os uploads daquele
   * quadro (como um lag). É temporização, não lógica: conta à parte. */
  if (rom[0x09D0] != rec[0x09D0]) {
    g_irq_timing_frames++;
    snes_compare_mark(ignore, 0x7E09D0, 0x7E09D0);
  }
  /* Fim do laço do escalonador. $09CE: o NMI grava $FF e o laço zera em
   * $00:8125, depois de passar por todos os slots. $A0: o slot em que o laço
   * está ($60 = slot 6, o descompressor, que fica com a CPU até o NMI). No
   * mesmo quadro lógico e sem tarefa dos slots 0 a 5 rodando, um lado ainda
   * percorrendo os slots e o outro já no fim (ou no slot 6) é temporização:
   * o código nativo chega lá antes. */
  bool loop_flag = rom[0x09CE] != rec[0x09CE] && (rom[0x09CE] | rec[0x09CE]) == 0xFF &&
                   (rom[0x09CE] == 0 || rec[0x09CE] == 0);
  bool loop_slot = rom[0xA0] != rec[0xA0] && (rom[0xA0] == 0x60 || rec[0xA0] == 0x60);
  if (loop_flag || loop_slot) {
    g_nmi_flag_frames++;
    snes_compare_mark(ignore, 0x7E09CE, 0x7E09CE);
    snes_compare_mark(ignore, 0x7E00A0, 0x7E00A0);
  }
  /* $09CF conta NMIs. Cada quadro é comparado a partir do mesmo estado, então
   * uma diferença de 1 quer dizer que o NMI caiu antes da virada do quadro de
   * um lado e depois do outro (o código nativo chega antes a uma escrita em
   * $4200 que dispara o NMI). Se o handler fez algo diferente, aparece nos
   * outros bytes. */
  if ((uint8_t)(rom[0x09CF] - rec[0x09CF] + 1) <= 2 && rom[0x09CF] != rec[0x09CF]) {
    g_nmi_count_frames++;
    snes_compare_mark(ignore, 0x7E09CF, 0x7E09CF);
  }
  /* Estado do slot 6 (descompressor): rodando ou já terminado depende de
   * quanto ele andou até o NMI. */
  if ((rom[0x90] != rec[0x90] && (rom[0x90] == 3 || rec[0x90] == 3)) || rom[0xF5] != rec[0xF5]) {
    g_slot6_timing_frames++;
    snes_compare_mark(ignore, 0x7E0090, 0x7E009F);
    snes_compare_mark(ignore, 0x7E00F5, 0x7E00F5);
  }
  /* Descompressor do slot 6 ($F5 ligado): ele cede a vez conforme o momento
   * do NMI, então o quanto andou por quadro depende da temporização. A saída
   * vai para o banco $7F a partir de $7F0000 e pode passar de $7F8000; o
   * ponteiro de escrita fica em registrador. No banco $7F, um byte só é
   * ignorado se um dos lados ainda não o escreveu neste quadro (igual ao
   * início do quadro): a frente de escrita. Se os dois escreveram valores
   * diferentes, é divergência. */
  if (rom[0xF5] || rec[0xF5] || before[0xF5]) {
    snes_compare_mark(ignore, 0x7E0000, 0x7E0004); /* contadores do laço dele */
    snes_compare_mark(ignore, 0x7E00F6, 0x7E00FE);
    for (uint32_t i = 0x10000; i < 0x20000; i++)
      if (rom[i] != rec[i] && (rom[i] == before[i] || rec[i] == before[i]))
        snes_compare_mark(ignore, 0x7E0000 + i, 0x7E0000 + i);
  }
}

/* A lógica do quadro terminou se nenhuma tarefa dos slots 0 a 5 está rodando
 * (estado 3). O slot 6 é o descompressor, que roda até o NMI. */
static bool frame_done(const uint8_t *wram) {
  /* No boot, antes das pilhas das tarefas ($36: $013F no slot 0), o quadro
   * vira com a RAM no meio da limpeza. */
  if (wram[0x36] != 0x3F || wram[0x37] != 0x01) return false;
  for (int slot = 0; slot < 6; slot++)
    if (wram[0x30 + slot * 0x10] == 3) return false;
  return true;
}

/* --- MSU-1 ------------------------------------------------------------------ */

/* As músicas são os blocos $11 a $31 da tabela em $09:8000. A faixa é a
 * música menos $11 (no X1, menos $10): conferido pelo som contra um pacote
 * real (docs/context/mmx2-motor.md). A $11, da abertura, fica no SPC. */
static const MmxMsuGame k_msu = {
    .id = "mmx2",
    .play_scene = 0x008465,
    .hook_new_song = 0x00847A,
    .hook_restart = 0x008486,
    .upload_song = 0x008476,
    .enqueue_stop = 0x0084F5,
    .ram_queue = 0x09A2,
    .ram_queue_wr = 0x09D3,
    .first_song = 0x12,
    .last_song = 0x31,
    .track_base = 0x11,
};

static void msu_init(const Options *o, const char *default_dir) { mmx_msu_init(&k_msu, o, default_dir); }

const SnesGame g_mmx2_game = {
    .id = "mmx2",
    .title = "Mega Man X2",
    .rom_toml = k_mmx2_rom_toml,
#ifdef MMX2_HAS_GEN
    .gen = &k_gen,
#endif
    .msu_init = msu_init,
    .msu_set_enabled = mmx_msu_set_enabled,
    .msu_after_frame = mmx_msu_after_frame,
    .msu_spc_stale = mmx_msu_spc_stale,
    .msu_after_load = mmx_msu_after_load,
    /* Laço de espera do X2: $00:8100: LDA $09CE; BEQ, até o NMI. */
    .overclock_factor = 3,
    .idle_first = 0x008100,
    .idle_last = 0x008105,
    .logical_frame_addr = 0x7E09CB, /* contador de quadros lógicos do escalonador */
    .compare_mask = compare_mask,
    .frame_done = frame_done,
    .compare_report = compare_report,
};

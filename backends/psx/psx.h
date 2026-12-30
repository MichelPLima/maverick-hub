/*
 * Runtime do PlayStation para os jogos do hub (X4 a X6).
 *
 * O console inteiro é uma estrutura só (Psx), sem ponteiros até o campo
 * host: save state e rebobinar copiam esse trecho, e dois consoles com o
 * mesmo estado e a mesma entrada fazem sempre a mesma coisa.
 *
 * Não há BIOS: as chamadas do kernel (tabelas A0, B0 e C0, eventos, tarefas,
 * exceções, controle e memory card) são refeitas em alto nível em psx_bios.c.
 *
 * O código do jogo roda de dois jeitos que dão o mesmo resultado, ciclo a
 * ciclo: no interpretador (psx_cpu.c) ou no C gerado por
 * tools/recompiler/psx_recomp.py. Os dois devolvem o controle ao laço de
 * psx_run_frame com o próximo endereço em pc, em vez de aninhar chamadas na
 * pilha nativa. Por isso a troca de tarefa, a interrupção e o save state
 * funcionam em qualquer ponto, sem fibers. Interrupções só entram entre
 * blocos: depois da instrução de atraso de um desvio.
 */
#ifndef MMX_BACKENDS_PSX_H
#define MMX_BACKENDS_PSX_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PSX_RAM_SIZE 0x200000u
#define PSX_CPU_HZ 33868800u
#define PSX_SPU_HZ 44100u
#define PSX_SPU_CYCLES 768u /* ciclos da CPU por amostra */

/* NTSC: 263 linhas de 3413 ciclos de um relógio de 53,693175 MHz. */
#define PSX_FRAME_CYCLES 566204u
#define PSX_LINES 263u
#define PSX_VBLANK_LINES 23u /* do começo do vblank até a primeira linha */
#define PSX_FRAME_HZ (33868800.0 / 566204.0)

#define PSX_VRAM_W 1024
#define PSX_VRAM_H 512
#define PSX_CARD_SIZE 0x20000u

/* Bits de I_STAT e I_MASK. */
enum {
  PSX_IRQ_VBLANK = 1u << 0, PSX_IRQ_GPU = 1u << 1, PSX_IRQ_CD = 1u << 2, PSX_IRQ_DMA = 1u << 3,
  PSX_IRQ_TMR0 = 1u << 4, PSX_IRQ_SIO = 1u << 7, PSX_IRQ_SPU = 1u << 9,
};

/* Eventos do relógio do console. */
typedef enum PsxEventId {
  PSX_EV_VBLANK, PSX_EV_TMR0, PSX_EV_TMR1, PSX_EV_TMR2, PSX_EV_CD, PSX_EV_CD_SECTOR, PSX_EV_SPU,
  PSX_EV_DMA0, PSX_EV_DMA1, PSX_EV_DMA2, PSX_EV_DMA3, PSX_EV_DMA4, PSX_EV_DMA5, PSX_EV_DMA6,
  PSX_EV_CARD, PSX_EV_SIO, PSX_EV_COUNT
} PsxEventId;

/* Botões, na ordem do controle digital (bit em 1 = apertado). */
enum {
  PSX_SELECT, PSX_L3, PSX_R3, PSX_START, PSX_UP, PSX_RIGHT, PSX_DOWN, PSX_LEFT,
  PSX_L2, PSX_R2, PSX_L1, PSX_R1, PSX_TRIANGLE, PSX_CIRCLE, PSX_CROSS, PSX_SQUARE, PSX_BUTTON_COUNT
};

typedef struct PsxTimer {
  uint32_t mode, target, base;
  uint64_t start; /* ciclo em que o contador valia base */
} PsxTimer;

typedef struct PsxDmaChannel {
  uint32_t madr, bcr, chcr;
} PsxDmaChannel;

typedef struct PsxGpu {
  uint32_t mode;       /* bits 0 a 10 de GP0(E1) */
  uint32_t stat_extra; /* bits 11, 12 e 24 do GPUSTAT; 0: GP1(09) liberou o bit 11 da página */
  bool rect_flip_x, rect_flip_y;
  uint8_t win_mask_x, win_mask_y, win_off_x, win_off_y;
  int32_t clip_x0, clip_y0, clip_x1, clip_y1; /* inclusive */
  int32_t off_x, off_y;
  /* Vídeo */
  uint32_t disp_x, disp_y, disp_x1, disp_x2, disp_y1, disp_y2, disp_mode;
  bool disp_off;
  uint32_t dma_dir;
  /* Comando em andamento */
  uint32_t fifo[16];
  uint32_t fifo_n, fifo_need;
  uint8_t cmd;
  uint8_t state; /* PSX_GP0_* em psx_gpu.c */
  uint32_t line_color, line_xy; /* polilinha: último ponto */
  bool line_has_prev;
  uint32_t xfer_x, xfer_y, xfer_w, xfer_h, xfer_cx, xfer_cy; /* CPU <-> VRAM */
  uint32_t read_latch;
  uint32_t field; /* conta os vblanks (campo e linha par ou ímpar) */
} PsxGpu;

typedef struct PsxVoice {
  uint32_t addr, repeat; /* em bytes */
  uint32_t counter;      /* 12 bits de fração */
  int16_t samples[28];
  int16_t hist[2];       /* decodificador ADPCM */
  int16_t last[3];       /* as três últimas amostras do bloco anterior */
  uint8_t flags;
  bool on, loaded, repeat_set;
  uint8_t phase; /* 0 parada, 1 ataque, 2 queda, 3 sustentação, 4 soltura */
  int32_t level;
  uint32_t env_counter;
  int32_t vol[2];
  uint32_t vol_counter[2];
  int16_t out; /* última saída, para a modulação de tom */
} PsxVoice;

typedef struct PsxSpu {
  uint16_t regs[0x140]; /* 1F801C00 a 1F801E7F */
  PsxVoice voice[24];
  uint32_t endx;
  uint32_t transfer_addr;
  uint32_t noise_counter;
  int16_t noise_level;
  uint32_t reverb_addr;
  bool reverb_phase;
  int32_t reverb_in[2], reverb_out[2];
  uint32_t capture_pos;
  int32_t main_vol[2];
  uint32_t main_vol_counter[2];
  bool irq_flag;
  uint64_t next_sample; /* ciclo da próxima amostra */
} PsxSpu;

#define PSX_XA_RING 16384 /* pares L,R já em 44.100 Hz */

typedef struct PsxCd {
  uint8_t index, ie, iflag;
  uint8_t params[16], param_n;
  uint8_t resp[16], resp_n, resp_pos;
  /* Resposta que espera a anterior ser reconhecida */
  struct { uint8_t irq, n; uint8_t data[16]; uint32_t delay; } queue[4];
  uint8_t queue_n;
  uint8_t mode, filter_file, filter_chan;
  bool motor, reading, playing, seeking, muted, adp_muted;
  uint32_t loc, cur, last_read;
  uint8_t sector[2352];   /* o do último INT1 */
  uint8_t incoming[2352]; /* lido, esperando a vez do INT1 */
  bool sector_ready;
  uint8_t fifo[2352];
  uint32_t fifo_pos, fifo_len;
  bool bfrd;
  uint8_t header[8];
  uint8_t vol_apply[4], vol_next[4]; /* LL, LR, RL, RR */
  /* XA-ADPCM */
  int32_t xa_hist[2][2];
  int16_t xa_last[2][3];
  uint32_t xa_phase;
  int16_t xa_ring[PSX_XA_RING][2];
  uint32_t xa_head, xa_count;
} PsxCd;

typedef struct PsxMdec {
  uint32_t cmd, remain; /* palavras que faltam do comando */
  bool dma_in, dma_out;
  uint8_t quant[2][64];
  int16_t scale[64];
  uint16_t in[0x20000 / 2]; /* um quadro comprimido (até 64 KB de palavras de 16 bits x 2) */
  uint32_t in_n, in_pos;    /* em meias palavras */
  uint32_t out[192];
  uint32_t out_n, out_pos;
} PsxMdec;

typedef struct PsxKEvent {
  bool used;
  uint32_t cls, spec, mode, func, status;
} PsxKEvent;

typedef struct PsxKFile {
  bool used;
  uint8_t slot, first; /* cartão e primeiro bloco do arquivo */
  uint32_t mode, pos, size;
} PsxKFile;

typedef struct PsxKernel {
  PsxKEvent events[64];
  PsxKFile files[16];
  uint32_t hook_buf;     /* HookEntryInt */
  uint32_t int_chain[4]; /* SysEnqIntRP */
  bool in_exception;
  uint8_t phase;         /* passo do tratamento da interrupção */
  uint8_t chain_pri;
  uint32_t chain_el;
  uint32_t deliver_cls, deliver_spec, deliver_at; /* evento sendo entregue */
  uint32_t deliver_ra;   /* DeliverEvent chamado pelo jogo: para onde voltar */
  uint32_t deliver_regs[34];
  uint32_t irq_todo;     /* bits de I_STAT que o kernel ainda vai tratar */
  uint32_t clear_rcnt[4];/* ChangeClearRCnt */
  bool clear_pad;        /* ChangeClearPad */
  uint32_t pad_buf[2], pad_len[2];
  bool pad_on;
  uint32_t pad_word;     /* PAD_init: endereço da palavra dos dois controles */
  uint32_t card_cls, card_spec; /* evento do memory card por entregar */
  uint32_t find_pos, find_slot;
  uint8_t find_name[24];
  uint32_t rand_seed;
  uint32_t heap_base, heap_size;
} PsxKernel;

/* Porta dos controles e o DualShock ligado nela (psx_sio.c). */
typedef struct PsxSio {
  uint16_t mode, ctrl, baud;
  uint8_t tx, rx, shift; /* shift: o byte que está no fio */
  bool tx_full, rx_full, irq;
  uint8_t step;
  uint8_t pos, cmd; /* conversa em andamento */
  bool talking;
  bool analog, config, next_config;
  uint8_t reply[6], motor_map[6];
  uint8_t motor[2]; /* o que o jogo pediu: pequeno (0 ou 1) e grande (0 a 255) */
  uint64_t ack_until;
} PsxSio;

struct Psx;
struct PsxScene; /* psx_scene.h */
typedef void (*PsxBlockFn)(struct Psx *p);

/* O que não é estado do console. */
typedef struct PsxHost {
  /* Lê um setor cru (2352 bytes). false: fora do disco. */
  bool (*read_sector)(void *user, uint32_t lba, uint8_t *out);
  void *user;
  uint32_t sectors;
  const PsxBlockFn *native; /* uma entrada por palavra da RAM, ou NULL */
  /* O CD escreveu na RAM ou, com len 0, o jogo limpou o cache de instruções:
   * pode haver código novo (psx_gen.c). NULL: ninguém quer saber. */
  void (*code_changed)(struct Psx *p, uint32_t addr, uint32_t len);
  void (*tty)(const char *text);
  void (*card_changed)(int slot); /* um cartão foi gravado */
  /* Som do quadro */
  int16_t audio[2 * 2048];
  int audio_frames;
  uint64_t native_blocks, interp_blocks; /* estatística */
  uint8_t *coverage; /* um byte por palavra da RAM: bloco começado ali pelo interpretador */
  bool log_bios, log_cd, log_irq;
  struct PsxScene *scene; /* imagens à parte (widescreen e quadro do meio), ou NULL */
  /* Alavanca direita do controle 1, x e y (0: no meio). Só chega ao jogo que
   * põe o controle no modo analógico. */
  int8_t right_stick[2];
  bool frame_done;
} PsxHost;

typedef struct Psx {
  /* CPU */
  uint32_t r[32], hi, lo, pc;
  uint32_t sr, cause, epc, badvaddr;
  uint64_t cycles, next_event;
  uint32_t gte_d[32], gte_c[32];
  /* Memória */
  uint8_t ram[PSX_RAM_SIZE];
  uint8_t scratch[1024];
  uint16_t vram[PSX_VRAM_W * PSX_VRAM_H];
  uint16_t spu_ram[0x40000];
  /* Aparelhos */
  uint32_t istat, imask;
  uint32_t memctl[9], ram_size, cache_ctl;
  uint64_t ev_time[PSX_EV_COUNT]; /* UINT64_MAX: desligado */
  uint64_t frame_start;           /* ciclo do último vblank */
  uint64_t frame;                 /* quantos vblanks já houve */
  PsxTimer timer[3];
  PsxDmaChannel dma[7];
  uint32_t dpcr, dicr;
  uint32_t sio[8];
  uint16_t buttons[2];
  PsxGpu gpu;
  PsxSpu spu;
  PsxCd cd;
  PsxMdec mdec;
  PsxKernel k;
  PsxSio sio0;

  /* Os cartões ficam fora do save state: carregar um não desfaz o que o jogo
   * gravou no cartão. */
  uint8_t card[2][PSX_CARD_SIZE];
  bool card_present[2];

  /* Daqui em diante nada é do console. */
  PsxHost host;
} Psx;

/* O console inteiro (comparador) e o que vai para o save state. Mudou a
 * estrutura: mude a versão. */
#define PSX_STATE_BYTES offsetof(Psx, host)
#define PSX_SAVE_BYTES offsetof(Psx, card)
#define PSX_STATE_VERSION 3
/* Traz um estado gravado por esta versão ou por uma anterior. false: não dá. */
bool psx_state_import(Psx *p, uint32_t version, const uint8_t *data, size_t size);

/* --- console (psx.c) ------------------------------------------------------ */

/* Zera tudo menos host e os cartões. */
void psx_reset(Psx *p);
/* Procura o executável do disco (SYSTEM.CNF) e o deixa pronto para rodar.
 * exe_name (opcional) recebe o nome dele. */
bool psx_boot_disc(Psx *p, char *exe_name, size_t n);
/* Copia um PS-X EXE para a RAM. */
bool psx_load_exe(Psx *p, const uint8_t *exe, size_t size);
/* Roda até o próximo vblank. O som sai em host.audio. */
void psx_run_frame(Psx *p);
/* O console está lendo dados do disco, sem som nem vídeo em tempo real. */
bool psx_cd_loading(const Psx *p);
/* Um passo do laço de psx_run_frame (um bloco, uma chamada do kernel ou os
 * aparelhos), para o comparador de tools/psx-run. */
void psx_begin_frame(Psx *p);
void psx_step(Psx *p);
/* Lê um arquivo do disco (até max bytes). Devolve o tamanho, 0 se não há. */
uint32_t psx_disc_file(Psx *p, const char *path, uint32_t *lba, uint8_t *out, uint32_t max);

void psx_event_set(Psx *p, PsxEventId ev, uint64_t when);
void psx_event_clear(Psx *p, PsxEventId ev);
void psx_poll(Psx *p);
void psx_irq_raise(Psx *p, uint32_t bits);

/* --- CPU ------------------------------------------------------------------ */

/* Roda um bloco (até a instrução de atraso de um desvio) no interpretador. */
void psx_interp_block(Psx *p);
/* Ciclos de uma instrução: o interpretador e o gerador usam a mesma conta. */
uint32_t psx_op_cycles(uint32_t op);

void psx_cop0_write(Psx *p, uint32_t n, uint32_t v);
uint32_t psx_cop0_read(Psx *p, uint32_t n);
void psx_cop0_rfe(Psx *p);
void psx_syscall(Psx *p, uint32_t pc);
void psx_break(Psx *p, uint32_t pc);
void psx_illegal(Psx *p, uint32_t pc, uint32_t op);

uint32_t psx_gte_read_data(Psx *p, uint32_t n);
void psx_gte_write_data(Psx *p, uint32_t n, uint32_t v);
uint32_t psx_gte_read_ctrl(Psx *p, uint32_t n);
void psx_gte_write_ctrl(Psx *p, uint32_t n, uint32_t v);
void psx_gte_command(Psx *p, uint32_t op);

/* --- barramento (psx_bus.c) ------------------------------------------------ */

uint32_t psx_io_read(Psx *p, uint32_t addr, int size);
void psx_io_write(Psx *p, uint32_t addr, uint32_t v, int size);

/* pend: ciclos do bloco nativo ainda não somados em cycles (o interpretador
 * passa 0). Só os registradores dos aparelhos precisam do ciclo certo. */
static inline uint32_t psx_rd32(Psx *p, uint32_t a, uint32_t pend) {
  uint32_t v, f = a & 0x1FFFFFFFu;
  if (f < 0x800000u) {
    memcpy(&v, p->ram + (f & 0x1FFFFCu), 4);
    return v;
  }
  if ((f & 0x1FFFFC00u) == 0x1F800000u) {
    memcpy(&v, p->scratch + (f & 0x3FCu), 4);
    return v;
  }
  p->cycles += pend;
  v = psx_io_read(p, a, 4);
  p->cycles -= pend;
  return v;
}
static inline uint32_t psx_rd16(Psx *p, uint32_t a, uint32_t pend) {
  uint16_t h;
  uint32_t v, f = a & 0x1FFFFFFFu;
  if (f < 0x800000u) {
    memcpy(&h, p->ram + (f & 0x1FFFFEu), 2);
    return h;
  }
  if ((f & 0x1FFFFC00u) == 0x1F800000u) {
    memcpy(&h, p->scratch + (f & 0x3FEu), 2);
    return h;
  }
  p->cycles += pend;
  v = psx_io_read(p, a, 2) & 0xFFFFu;
  p->cycles -= pend;
  return v;
}
static inline uint32_t psx_rd8(Psx *p, uint32_t a, uint32_t pend) {
  uint32_t v, f = a & 0x1FFFFFFFu;
  if (f < 0x800000u) return p->ram[f & 0x1FFFFFu];
  if ((f & 0x1FFFFC00u) == 0x1F800000u) return p->scratch[f & 0x3FFu];
  p->cycles += pend;
  v = psx_io_read(p, a, 1) & 0xFFu;
  p->cycles -= pend;
  return v;
}
static inline void psx_wr32(Psx *p, uint32_t a, uint32_t v, uint32_t pend) {
  uint32_t f = a & 0x1FFFFFFFu;
  if (f < 0x800000u) {
    memcpy(p->ram + (f & 0x1FFFFCu), &v, 4);
    return;
  }
  if ((f & 0x1FFFFC00u) == 0x1F800000u) {
    memcpy(p->scratch + (f & 0x3FCu), &v, 4);
    return;
  }
  p->cycles += pend;
  psx_io_write(p, a, v, 4);
  p->cycles -= pend;
}
static inline void psx_wr16(Psx *p, uint32_t a, uint32_t v, uint32_t pend) {
  uint16_t h = (uint16_t)v;
  uint32_t f = a & 0x1FFFFFFFu;
  if (f < 0x800000u) {
    memcpy(p->ram + (f & 0x1FFFFEu), &h, 2);
    return;
  }
  if ((f & 0x1FFFFC00u) == 0x1F800000u) {
    memcpy(p->scratch + (f & 0x3FEu), &h, 2);
    return;
  }
  p->cycles += pend;
  psx_io_write(p, a, v, 2);
  p->cycles -= pend;
}
static inline void psx_wr8(Psx *p, uint32_t a, uint32_t v, uint32_t pend) {
  uint32_t f = a & 0x1FFFFFFFu;
  if (f < 0x800000u) {
    p->ram[f & 0x1FFFFFu] = (uint8_t)v;
    return;
  }
  if ((f & 0x1FFFFC00u) == 0x1F800000u) {
    p->scratch[f & 0x3FFu] = (uint8_t)v;
    return;
  }
  p->cycles += pend;
  psx_io_write(p, a, v, 1);
  p->cycles -= pend;
}

/* lwl, lwr, swl e swr. */
static inline uint32_t psx_lwl(Psx *p, uint32_t a, uint32_t cur, uint32_t pend) {
  uint32_t w = psx_rd32(p, a & ~3u, pend), s = (a & 3u) * 8;
  return (cur & (0x00FFFFFFu >> s)) | (w << (24 - s));
}
static inline uint32_t psx_lwr(Psx *p, uint32_t a, uint32_t cur, uint32_t pend) {
  uint32_t w = psx_rd32(p, a & ~3u, pend), s = (a & 3u) * 8;
  return (cur & (uint32_t)(0xFFFFFF00ull << (24 - s))) | (w >> s);
}
static inline void psx_swl(Psx *p, uint32_t a, uint32_t v, uint32_t pend) {
  uint32_t w = psx_rd32(p, a & ~3u, pend), s = (a & 3u) * 8;
  psx_wr32(p, a & ~3u, (w & (uint32_t)(0xFFFFFF00ull << s)) | (v >> (24 - s)), pend);
}
static inline void psx_swr(Psx *p, uint32_t a, uint32_t v, uint32_t pend) {
  uint32_t w = psx_rd32(p, a & ~3u, pend), s = (a & 3u) * 8;
  psx_wr32(p, a & ~3u, (w & (0x00FFFFFFu >> (24 - s))) | (v << s), pend);
}

static inline void psx_div(Psx *p, uint32_t a, uint32_t b) {
  if (b == 0) {
    p->lo = (int32_t)a < 0 ? 1u : 0xFFFFFFFFu;
    p->hi = a;
  } else if (a == 0x80000000u && b == 0xFFFFFFFFu) {
    p->lo = a;
    p->hi = 0;
  } else {
    p->lo = (uint32_t)((int32_t)a / (int32_t)b);
    p->hi = (uint32_t)((int32_t)a % (int32_t)b);
  }
}
static inline void psx_divu(Psx *p, uint32_t a, uint32_t b) {
  p->lo = b ? a / b : 0xFFFFFFFFu;
  p->hi = b ? a % b : a;
}
static inline void psx_mult(Psx *p, uint32_t a, uint32_t b) {
  uint64_t v = (uint64_t)((int64_t)(int32_t)a * (int32_t)b);
  p->lo = (uint32_t)v;
  p->hi = (uint32_t)(v >> 32);
}
static inline void psx_multu(Psx *p, uint32_t a, uint32_t b) {
  uint64_t v = (uint64_t)a * b;
  p->lo = (uint32_t)v;
  p->hi = (uint32_t)(v >> 32);
}

/* --- kernel em alto nível (psx_bios.c) -------------------------------------- */

void psx_bios_reset(Psx *p);
/* pc está abaixo de 0x80010000: uma chamada do kernel ou a volta de uma. */
void psx_bios_exec(Psx *p);
void psx_bios_interrupt(Psx *p);
void psx_bios_card_event(Psx *p);
/* O kernel tem um evento atrasado (memory card) para entregar. */
void psx_card_format(uint8_t *card);

/* --- aparelhos -------------------------------------------------------------- */

void psx_gpu_reset(Psx *p);
void psx_gpu_gp0(Psx *p, uint32_t v);
void psx_gpu_gp1(Psx *p, uint32_t v);
uint32_t psx_gpu_read(Psx *p);
uint32_t psx_gpu_stat(Psx *p);
/* Tamanho e imagem da tela (RGBA, bytes R,G,B,A; out com pelo menos 640x512). */
void psx_gpu_display_size(const Psx *p, int *w, int *h);
void psx_gpu_display(const Psx *p, uint32_t *out, int pitch);

void psx_spu_reset(Psx *p);
uint32_t psx_spu_read(Psx *p, uint32_t reg);
void psx_spu_write(Psx *p, uint32_t reg, uint32_t v);
void psx_spu_dma(Psx *p, uint32_t *words, uint32_t n, bool to_spu);
/* Gera as amostras até o ciclo atual. */
void psx_spu_sync(Psx *p);

void psx_cd_reset(Psx *p);
uint32_t psx_cd_read(Psx *p, uint32_t reg);
void psx_cd_write(Psx *p, uint32_t reg, uint32_t v);
uint32_t psx_cd_dma_word(Psx *p);
void psx_cd_event(Psx *p);
void psx_cd_sector_event(Psx *p);
/* Próximo par de amostras do disco (44.100 Hz). */
void psx_cd_audio(Psx *p, int32_t *l, int32_t *r);

void psx_mdec_reset(Psx *p);
uint32_t psx_mdec_read(Psx *p, uint32_t reg);
void psx_mdec_write(Psx *p, uint32_t reg, uint32_t v);
void psx_mdec_dma_in(Psx *p, uint32_t word);
bool psx_mdec_dma_out(Psx *p, uint32_t *word); /* false: sem dados */

void psx_sio_reset(Psx *p);
uint32_t psx_sio_read(Psx *p, uint32_t reg);
void psx_sio_write(Psx *p, uint32_t reg, uint32_t v);
void psx_sio_event(Psx *p);

/* Temporizadores e DMA (psx_bus.c) */
void psx_timers_reset(Psx *p);
void psx_timer_event(Psx *p, int n);
void psx_dma_done(Psx *p, int ch);

void psx_log(Psx *p, const char *fmt, ...);

#ifdef __cplusplus
}
#endif

#endif

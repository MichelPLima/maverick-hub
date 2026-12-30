/*
 * Porta serial dos controles (1F801040 a 1F80104E), com um DualShock na
 * entrada 1. O X4 lê o controle pelo kernel (psx_bios.c); o X5 e o X6 conversam
 * com ele direto, pela biblioteca da Sony que mexe nos motores. Escrito a
 * partir da documentação pública (psx-spx).
 *
 * Cada byte leva o tempo dele no fio; o controle confirma (ACK, interrupção 7)
 * todos menos o último. O memory card não passa por aqui: é do kernel.
 */
#include "psx.h"

#define ACK_CYCLES 450u /* do fim do byte até a confirmação */
#define ACK_LENGTH 100u

enum { CTRL_TX_ON = 1 << 0, CTRL_SELECT = 1 << 1, CTRL_ACK = 1 << 4, CTRL_RESET = 1 << 6, CTRL_ACK_IRQ = 1 << 12,
       CTRL_SLOT = 1 << 13 };
enum { STEP_IDLE, STEP_BYTE, STEP_ACK };

/* --- o controle --------------------------------------------------------------- */

static void pad_drop(PsxSio *s) {
  s->pos = 0;
  s->talking = false;
}

/* As respostas de cada comando a partir do quarto byte. */
static void pad_reply(const Psx *p, PsxSio *s) {
  static const uint8_t k_model[6] = {1, 2, 0, 2, 1, 0}, k_47[6] = {0, 0, 2, 0, 1, 0};
  memset(s->reply, 0, sizeof(s->reply));
  if (s->cmd == 0x42 || (s->cmd == 0x43 && !s->config)) {
    uint16_t b = (uint16_t)~p->buttons[0];
    if (!s->analog) b |= 1u << PSX_L3 | 1u << PSX_R3;
    s->reply[0] = (uint8_t)b;
    s->reply[1] = (uint8_t)(b >> 8);
    memset(s->reply + 2, 0x80, 4); /* a alavanca esquerda já vem como direcional */
    s->reply[2] ^= (uint8_t)p->host.right_stick[0];
    s->reply[3] ^= (uint8_t)p->host.right_stick[1];
  } else if (s->cmd == 0x45) {
    memcpy(s->reply, k_model, 6);
    s->reply[2] = s->analog;
  } else if (s->cmd == 0x47) {
    memcpy(s->reply, k_47, 6);
  } else if (s->cmd == 0x4D) {
    memcpy(s->reply, s->motor_map, 6);
  }
}

/* O jogo manda in e recebe o que se devolve. *ack: há mais bytes. */
static uint8_t pad_byte(Psx *p, uint8_t in, bool *ack) {
  PsxSio *s = &p->sio0;
  *ack = false;
  if (s->pos == 0) {
    s->talking = in == 0x01 && !(s->ctrl & CTRL_SLOT);
    *ack = s->talking;
    s->pos = 1;
    return 0xFF;
  }
  if (!s->talking) return 0xFF;
  uint8_t id = s->config ? 0xF3 : s->analog ? 0x73 : 0x41;
  if (s->pos == 1) {
    bool known = in == 0x42 || in == 0x43 || (s->config && in >= 0x40 && in <= 0x4F);
    s->cmd = in;
    s->talking = *ack = known;
    if (known) pad_reply(p, s);
    s->pos = 2;
    return id;
  }
  if (s->pos == 2) {
    *ack = true;
    s->pos = 3;
    return 0x5A;
  }
  int i = s->pos - 3, n = (id & 15) * 2;
  uint8_t out = s->reply[i];
  switch (s->cmd) {
    case 0x42:
      if (s->motor_map[i] == 0) s->motor[0] = in & 1;
      if (s->motor_map[i] == 1) s->motor[1] = in;
      break;
    case 0x43:
      if (i == 0) s->next_config = in == 1;
      break;
    case 0x44:
      if (i == 0) s->analog = in == 1;
      break;
    case 0x46:
      if (i == 0) {
        static const uint8_t k_act[2][4] = {{1, 2, 0, 10}, {1, 1, 1, 20}};
        if (in < 2) memcpy(s->reply + 2, k_act[in], 4);
      }
      break;
    case 0x4C:
      if (i == 0 && in < 2) s->reply[3] = in ? 7 : 4;
      break;
    case 0x4D: s->motor_map[i] = in; break;
    default: break;
  }
  s->pos++;
  *ack = i + 1 < n;
  if (!*ack) {
    if (s->cmd == 0x43) s->config = s->next_config;
    s->talking = false;
  }
  return out;
}

/* --- a porta ---------------------------------------------------------------------- */

static void start_byte(Psx *p) {
  PsxSio *s = &p->sio0;
  if (!s->tx_full || s->step == STEP_BYTE || !(s->ctrl & CTRL_TX_ON) || !(s->ctrl & CTRL_SELECT)) return;
  s->tx_full = false;
  s->shift = s->tx;
  s->step = STEP_BYTE;
  uint32_t baud = s->baud ? s->baud : 0x88u;
  psx_event_set(p, PSX_EV_SIO, p->cycles + baud * 8u);
}

void psx_sio_event(Psx *p) {
  PsxSio *s = &p->sio0;
  if (s->step == STEP_BYTE) {
    bool ack;
    s->rx = pad_byte(p, s->shift, &ack);
    s->rx_full = true;
    s->step = ack ? STEP_ACK : STEP_IDLE;
    if (ack) psx_event_set(p, PSX_EV_SIO, p->cycles + ACK_CYCLES);
    else start_byte(p);
  } else if (s->step == STEP_ACK) {
    s->step = STEP_IDLE;
    s->ack_until = p->cycles + ACK_LENGTH;
    if ((s->ctrl & CTRL_ACK_IRQ) && !s->irq) {
      s->irq = true;
      psx_irq_raise(p, PSX_IRQ_SIO);
    }
    start_byte(p);
  }
}

uint32_t psx_sio_read(Psx *p, uint32_t reg) {
  PsxSio *s = &p->sio0;
  switch (reg & ~1u) {
    case 0x0: {
      uint8_t v = s->rx_full ? s->rx : 0xFF;
      if (!(reg & 1)) s->rx_full = false;
      return v;
    }
    case 0x4: {
      uint32_t v = 0;
      if (!s->tx_full) v |= 1u;
      if (s->rx_full) v |= 2u;
      if (!s->tx_full && s->step != STEP_BYTE) v |= 4u;
      if (p->cycles < s->ack_until) v |= 0x80u;
      if (s->irq) v |= 0x200u;
      return v;
    }
    case 0x8: return s->mode;
    case 0xA: return s->ctrl;
    case 0xE: return s->baud;
    default: return 0;
  }
}

void psx_sio_write(Psx *p, uint32_t reg, uint32_t v) {
  PsxSio *s = &p->sio0;
  switch (reg) {
    case 0x0:
      s->tx = (uint8_t)v;
      s->tx_full = true;
      start_byte(p);
      break;
    case 0x8: s->mode = (uint16_t)v; break;
    case 0xA: {
      uint16_t old = s->ctrl;
      if (v & CTRL_RESET) {
        s->mode = s->ctrl = s->baud = 0;
        s->tx_full = s->rx_full = s->irq = false;
        s->step = STEP_IDLE;
        psx_event_clear(p, PSX_EV_SIO);
        pad_drop(s);
        break;
      }
      if (v & CTRL_ACK) s->irq = false;
      s->ctrl = (uint16_t)(v & ~(uint32_t)CTRL_ACK);
      if (!(s->ctrl & CTRL_SELECT) || ((old ^ s->ctrl) & CTRL_SLOT)) {
        pad_drop(s);
        s->rx_full = false;
        s->step = STEP_IDLE;
        psx_event_clear(p, PSX_EV_SIO);
      }
      start_byte(p);
      break;
    }
    case 0xE: s->baud = (uint16_t)v; break;
    default: break;
  }
}

void psx_sio_reset(Psx *p) {
  memset(&p->sio0, 0, sizeof(p->sio0));
  memset(p->sio0.motor_map, 0xFF, sizeof(p->sio0.motor_map));
}

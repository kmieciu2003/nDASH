#pragma once
#include <stdbool.h>
#include <stdint.h>

// VW TP 2.0: the diagnostic transport of VAG over CAN (PQ35: Golf V, Passat B6), as in
// pican/ui/vag/tp20.py, written as a state machine with no RTOS so that it is tested on a PC.
// The owner feeds it the received frames (tp20_rx) and sends what tp20_poll gives back;
// all the times are milliseconds of one clock.
//
//   setup:   us -> 0x200 [module, C0, 00, 10, rxLo, rxHi, 01]
//            module -> 0x200+module [00, D0, rxLo, rxHi, txLo, txHi, 01]
//   params:  A0 0F 8A FF 32 FF -> A1 ... (byte 4 of A1 = T3, the gap the module wants between our frames)
//   data:    byte 0 = opcode | sequence: 0x0_ / 0x1_ wait for an ACK (0x1_ = last), 0x2_ / 0x3_ do not;
//            ACK 0xB_ = ready, 0x9_ = not ready, the number is the next expected sequence. The first
//            packet of a message starts with a 2-byte length; bit 15 = another message follows.
//   channel: A3 -> A1 (test, both ways), A8 = close.
//
// Only one-packet requests (up to 5 payload bytes) are sent: enough for KWP 10 89 and 21 gg.

#define TP20_SETUP_ID 0x200
#define TP20_RESPONSE_MAX 256
#define TP20_TXQ 4

typedef struct {
  uint32_t id;
  uint8_t len;
  uint8_t d[8];
} tp20_frame_t;

typedef enum {
  TP20_CLOSED,
  TP20_OPENING,  // setup sent, waiting for D0
  TP20_PARAMS,   // A0 sent, waiting for A1
  TP20_READY,    // the channel is up, a request may be sent
  TP20_BUSY,     // a request is on its way, or its answer
  TP20_DONE,     // the answer is in tp20_response(); a new request may be sent
  TP20_FAILED,   // see error; tp20_open() starts again
} tp20_state_t;

typedef struct {
  uint8_t module;
  uint16_t our_rx;
  uint16_t rx_id, tx_id;  // given by the module: we receive on rx_id and send to tx_id
  tp20_state_t state;
  const char *error;
  uint32_t t3;
  uint32_t last_tx;
  bool sent_any;
  uint32_t deadline;
  bool wait_ack;          // BUSY: waiting for the ACK of our packet (else for the answer)
  uint8_t seq_tx;
  tp20_frame_t request;   // the packet in flight, for a repeat
  uint8_t retries;
  bool resend;
  uint32_t resend_at;
  bool ka_pending;        // our A3 waits for A1
  uint32_t ka_deadline;
  tp20_frame_t txq[TP20_TXQ];
  uint8_t txq_n;
  uint8_t msg[TP20_RESPONSE_MAX];
  int msg_len;
  uint8_t resp[TP20_RESPONSE_MAX];
  int resp_len;
} tp20_t;

void tp20_init(tp20_t *c, uint8_t module, uint16_t our_rx);
void tp20_open(tp20_t *c, uint32_t now);
bool tp20_request(tp20_t *c, const uint8_t *payload, uint8_t n, uint32_t now);
void tp20_rx(tp20_t *c, const tp20_frame_t *f, uint32_t now);
bool tp20_poll(tp20_t *c, uint32_t now, tp20_frame_t *out);
const uint8_t *tp20_response(const tp20_t *c, int *len);
void tp20_close(tp20_t *c);

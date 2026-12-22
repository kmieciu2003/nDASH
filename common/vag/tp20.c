#include "tp20.h"

#include <string.h>

#define SETUP_TIMEOUT_MS 1000
#define FRAME_TIMEOUT_MS 500    // an ACK, A1
#define ANSWER_TIMEOUT_MS 2000  // the answer to a request, renewed by each packet
#define IDLE_KEEPALIVE_MS 1000
#define RESEND_MS 50
#define RESEND_MAX 5

static const uint8_t PARAMS[5] = {0x0F, 0x8A, 0xFF, 0x32, 0xFF};  // block 15, T1 100 ms, T3 5 ms

static bool after(uint32_t now, uint32_t t) { return (int32_t)(now - t) >= 0; }

static void push(tp20_t *c, uint32_t id, const uint8_t *d, uint8_t n)
{
  if (c->txq_n >= TP20_TXQ)
  {
    return;  // cannot happen with one request in flight; better a lost frame than a smashed one
  }
  tp20_frame_t *f = &c->txq[c->txq_n++];
  f->id = id;
  f->len = n;
  memcpy(f->d, d, n);
}

static void push1(tp20_t *c, uint8_t b) { push(c, c->tx_id, &b, 1); }

static void push_params(tp20_t *c, uint8_t op)
{
  uint8_t d[6] = {op};
  memcpy(d + 1, PARAMS, sizeof(PARAMS));
  push(c, c->tx_id, d, sizeof(d));
}

static void fail(tp20_t *c, const char *why)
{
  const bool open = c->state >= TP20_PARAMS && c->state <= TP20_DONE;
  c->state = TP20_FAILED;
  c->error = why;
  c->txq_n = 0;
  c->resend = false;
  c->ka_pending = false;
  if (open)
  {
    push1(c, 0xA8);
  }
}

// The T3 byte: the 2 top bits are the unit (0.1 / 1 / 10 / 100 ms), the rest the count.
static uint32_t timing_ms(uint8_t b)
{
  static const uint32_t tenths[4] = {1, 10, 100, 1000};
  return (b & 0x3F) * tenths[b >> 6] / 10;
}

void tp20_init(tp20_t *c, uint8_t module, uint16_t our_rx)
{
  memset(c, 0, sizeof(*c));
  c->module = module;
  c->our_rx = our_rx;
}

void tp20_open(tp20_t *c, uint32_t now)
{
  c->state = TP20_OPENING;
  c->error = NULL;
  c->rx_id = c->tx_id = 0;
  c->t3 = 0;
  c->seq_tx = 0;
  c->resend = c->ka_pending = false;
  c->deadline = now + SETUP_TIMEOUT_MS;
  const uint8_t d[7] = {c->module, 0xC0, 0x00, 0x10, (uint8_t)(c->our_rx & 0xFF), (uint8_t)(c->our_rx >> 8), 0x01};
  push(c, TP20_SETUP_ID, d, sizeof(d));
}

void tp20_close(tp20_t *c)
{
  if (c->state >= TP20_PARAMS && c->state <= TP20_DONE)
  {
    c->txq_n = 0;
    push1(c, 0xA8);
  }
  c->state = TP20_CLOSED;
  c->resend = c->ka_pending = false;
}

bool tp20_request(tp20_t *c, const uint8_t *payload, uint8_t n, uint32_t now)
{
  if ((c->state != TP20_READY && c->state != TP20_DONE) || n > 5)
  {
    return false;
  }
  tp20_frame_t *q = &c->request;
  q->id = c->tx_id;
  q->len = (uint8_t)(3 + n);
  q->d[0] = (uint8_t)(0x10 | c->seq_tx);  // the last packet, waits for an ACK
  q->d[1] = 0;
  q->d[2] = n;
  memcpy(q->d + 3, payload, n);
  c->seq_tx = (c->seq_tx + 1) & 0x0F;
  push(c, q->id, q->d, q->len);
  c->state = TP20_BUSY;
  c->wait_ack = true;
  c->retries = 0;
  c->resend = false;
  c->msg_len = c->resp_len = 0;
  c->deadline = now + FRAME_TIMEOUT_MS;
  return true;
}

// The last packet of a message: glue its payload to the answer.
static void message_done(tp20_t *c, uint32_t now)
{
  if (c->msg_len < 2)
  {
    fail(c, "message without a length");
    return;
  }
  const unsigned length = ((unsigned)c->msg[0] << 8) | c->msg[1];
  int n = (int)(length & 0x7FFF);
  if (n > c->msg_len - 2)
  {
    n = c->msg_len - 2;
  }
  const uint8_t *p = c->msg + 2;
  c->msg_len = 0;
  if (c->resp_len == 0 && n >= 3 && p[0] == 0x7F && p[2] == 0x78)
  {
    c->deadline = now + ANSWER_TIMEOUT_MS;  // "wait", the answer comes later
    return;
  }
  if (c->resp_len > 0 && n > 0 && p[0] == c->resp[0])
  {
    p++;  // a continued answer repeats its first byte (58 03 | 58 codes | ...)
    n--;
  }
  if (c->resp_len + n > TP20_RESPONSE_MAX)
  {
    n = TP20_RESPONSE_MAX - c->resp_len;
  }
  memcpy(c->resp + c->resp_len, p, n);
  c->resp_len += n;
  if (length & 0x8000)
  {
    c->deadline = now + ANSWER_TIMEOUT_MS;
  }
  else
  {
    c->state = TP20_DONE;
  }
}

static void channel_frame(tp20_t *c, const tp20_frame_t *f, uint32_t now)
{
  const uint8_t b0 = f->d[0], op = b0 & 0xF0, seq = b0 & 0x0F;
  if (b0 == 0xA3)
  {
    push_params(c, 0xA1);  // the module tests the channel
    return;
  }
  if (b0 == 0xA8)
  {
    fail(c, "the module closed the channel");
    return;
  }
  if (b0 == 0xA1)
  {
    c->ka_pending = false;  // the answer to our A3, maybe a late one
    return;
  }
  if (op == 0xA0)
  {
    return;
  }
  if (c->state != TP20_BUSY)
  {
    return;  // nothing asked: a late packet
  }
  if (c->wait_ack)
  {
    if (op != 0xB0 && op != 0x90)
    {
      fail(c, "a packet instead of the ACK");
      return;
    }
    if (seq != c->seq_tx)
    {
      // the ACK carries the number of the packet we sent: not taken, send it again
      if (++c->retries > RESEND_MAX)
      {
        fail(c, "the module does not take the packet");
        return;
      }
      c->resend = true;
      c->resend_at = now + RESEND_MS;
      c->deadline = now + FRAME_TIMEOUT_MS;
      return;
    }
    // B_: taken; 9_ after the last packet: taken, the answer comes when the module is ready
    c->wait_ack = false;
    c->deadline = now + ANSWER_TIMEOUT_MS;
    return;
  }
  if (op == 0xB0 || op == 0x90)
  {
    return;
  }
  if (op != 0x00 && op != 0x10 && op != 0x20 && op != 0x30)
  {
    return;
  }
  for (int i = 1; i < f->len && c->msg_len < TP20_RESPONSE_MAX; i++)
  {
    c->msg[c->msg_len++] = f->d[i];
  }
  c->deadline = now + ANSWER_TIMEOUT_MS;
  if (op == 0x00 || op == 0x10)
  {
    push1(c, (uint8_t)(0xB0 | ((seq + 1) & 0x0F)));
  }
  if (op == 0x10 || op == 0x30)
  {
    message_done(c, now);
  }
}

void tp20_rx(tp20_t *c, const tp20_frame_t *f, uint32_t now)
{
  if (f->len == 0)
  {
    return;
  }
  if (c->state == TP20_OPENING)
  {
    if (f->id != (uint32_t)(TP20_SETUP_ID + c->module))
    {
      return;
    }
    if (f->len < 6 || f->d[1] != 0xD0)
    {
      fail(c, "the module refused the channel");
      return;
    }
    c->rx_id = (uint16_t)(f->d[2] | ((f->d[3] & 0x07) << 8));
    c->tx_id = (uint16_t)(f->d[4] | ((f->d[5] & 0x07) << 8));
    push_params(c, 0xA0);
    c->state = TP20_PARAMS;
    c->deadline = now + FRAME_TIMEOUT_MS;
    return;
  }
  if (c->state < TP20_PARAMS || c->state > TP20_DONE || f->id != c->rx_id)
  {
    return;
  }
  if (c->state == TP20_PARAMS)
  {
    if (f->d[0] != 0xA1)
    {
      fail(c, "wrong channel parameters");
      return;
    }
    if (f->len >= 5)
    {
      c->t3 = timing_ms(f->d[4]) + 3;
    }
    c->seq_tx = 0;
    c->state = TP20_READY;
    return;
  }
  channel_frame(c, f, now);
}

bool tp20_poll(tp20_t *c, uint32_t now, tp20_frame_t *out)
{
  switch (c->state)
  {
  case TP20_OPENING:
  case TP20_PARAMS:
    if (after(now, c->deadline))
    {
      fail(c, "no answer from the module");
    }
    break;
  case TP20_BUSY:
    if (c->resend && after(now, c->resend_at))
    {
      c->resend = false;
      push(c, c->request.id, c->request.d, c->request.len);
    }
    if (after(now, c->deadline) && c->state == TP20_BUSY)
    {
      fail(c, c->wait_ack ? "no ACK" : "no answer");
    }
    break;
  case TP20_READY:
  case TP20_DONE:
    if (c->ka_pending && after(now, c->ka_deadline))
    {
      fail(c, "no answer to the keep-alive");
    }
    else if (!c->ka_pending && c->txq_n == 0 && c->sent_any && after(now, c->last_tx + IDLE_KEEPALIVE_MS))
    {
      push1(c, 0xA3);
      c->ka_pending = true;
      c->ka_deadline = now + FRAME_TIMEOUT_MS;
    }
    break;
  default:
    break;
  }

  if (c->txq_n == 0 || (c->sent_any && !after(now, c->last_tx + c->t3)))
  {
    return false;
  }
  *out = c->txq[0];
  memmove(&c->txq[0], &c->txq[1], sizeof(c->txq[0]) * (--c->txq_n));
  c->last_tx = now;
  c->sent_any = true;
  return true;
}

const uint8_t *tp20_response(const tp20_t *c, int *len)
{
  *len = c->state == TP20_DONE ? c->resp_len : 0;
  return c->resp;
}

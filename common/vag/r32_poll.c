#include "r32_poll.h"

#include <string.h>

#define RETRY_MS 2000         // a failed channel opens again after this
#define BUSY_WAIT_MS 300      // 7F xx 21: ask again after this
#define BUSY_MAX 10
#define CLUSTER_EVERY_MS 300  // also keeps its channel open (it closes after ~1 s of silence)
#define ENGINE_SLOW_EVERY 10  // group 4 every that many rounds

static const struct {
  uint8_t module;
  uint16_t our_rx;
} CHANNELS[R32_CHANNELS] = {{0x01, 0x300}, {0x07, 0x303}};

// Group [field] -> signal, checked in the car (pican README, "Używane pola").
static const struct {
  uint8_t ch, group, field;
  const char *signal;
} FIELDS[] = {
    {R32_ENGINE, 1, 0, "rpm"},  {R32_ENGINE, 1, 1, "coolant"}, {R32_ENGINE, 5, 2, "speed"},
    {R32_ENGINE, 4, 1, "vbat"}, {R32_ENGINE, 4, 3, "iat"},     {R32_CLUSTER, 3, 2, "oil_temp"},
};

static bool after(uint32_t now, uint32_t t) { return (int32_t)(now - t) >= 0; }

void r32_init(r32_t *r, r32_value_fn cb, void *ctx)
{
  memset(r, 0, sizeof(*r));
  r->cb = cb;
  r->ctx = ctx;
  for (int i = 0; i < R32_CHANNELS; i++)
  {
    tp20_init(&r->ch[i].tp, CHANNELS[i].module, CHANNELS[i].our_rx);
  }
}

void r32_rx(r32_t *r, const tp20_frame_t *f, uint32_t now)
{
  for (int i = 0; i < R32_CHANNELS; i++)
  {
    tp20_rx(&r->ch[i].tp, f, now);  // each channel takes only the IDs of its module
  }
}

// The group of the engine for this step of the round: 1, 5 and every tenth round also 4.
static uint8_t engine_group(const r32_chan_t *c)
{
  static const uint8_t groups[] = {1, 5, 4};
  return groups[c->step];
}

static void next_group(r32_chan_t *c, int idx)
{
  if (idx == R32_CLUSTER)
  {
    return;
  }
  const uint8_t steps = c->cycle % ENGINE_SLOW_EVERY == 0 ? 3 : 2;
  if (++c->step >= steps)
  {
    c->step = 0;
    c->cycle++;
  }
}

static void give_up(r32_chan_t *c, const char *why, uint32_t now)
{
  tp20_close(&c->tp);  // A8 goes out with the next polls
  c->error = why;
  c->errors++;
  c->active = c->session = false;
  c->service = 0;
  c->retry_at = now + RETRY_MS;
}

static void publish(r32_t *r, int idx, uint8_t group, const uint8_t *resp, int len)
{
  kwp_field_t f[4];
  const int n = kwp_parse_group(resp, len, group, f, 4);
  for (size_t i = 0; i < sizeof(FIELDS) / sizeof(FIELDS[0]); i++)
  {
    if (FIELDS[i].ch == idx && FIELDS[i].group == group && FIELDS[i].field < n && f[FIELDS[i].field].ok)
    {
      r->cb(r->ctx, FIELDS[i].signal, f[FIELDS[i].field].v);
    }
  }
}

// The answer to the request in flight.
static void answered(r32_t *r, int idx, uint32_t now)
{
  r32_chan_t *c = &r->ch[idx];
  int len = 0;
  const uint8_t *resp = tp20_response(&c->tp, &len);
  const uint8_t service = c->service;
  c->service = 0;
  switch (kwp_classify(resp, len, service))
  {
  case KWP_OK:
    c->busy = 0;
    if (service == 0x10)
    {
      c->session = true;
      return;
    }
    c->reads++;
    publish(r, idx, c->group, resp, len);
    next_group(c, idx);
    return;
  case KWP_BUSY:
    if (++c->busy > BUSY_MAX)
    {
      give_up(c, "the module stays busy", now);
      return;
    }
    c->next_at = now + BUSY_WAIT_MS;  // the same group (or session) again
    return;
  case KWP_REJECT:
    c->busy = 0;
    if (service == 0x10)
    {
      give_up(c, "the module refused the session", now);
      return;
    }
    next_group(c, idx);  // no such group here: the channel stays
    return;
  default:
    give_up(c, "a wrong answer", now);
    return;
  }
}

static void step(r32_t *r, int idx, uint32_t now)
{
  r32_chan_t *c = &r->ch[idx];
  tp20_t *tp = &c->tp;
  if (tp->state == TP20_FAILED && c->active)
  {
    c->error = tp->error;
    c->errors++;
    c->active = c->session = false;
    c->service = 0;
    c->retry_at = now + RETRY_MS;
  }
  if (tp->state == TP20_FAILED || tp->state == TP20_CLOSED)
  {
    if (!c->active && after(now, c->retry_at) && tp->txq_n == 0)
    {
      tp20_open(tp, now);
      c->active = true;
      c->busy = 0;
      c->next_at = now;
    }
    return;
  }
  if (tp->state == TP20_DONE && c->service)
  {
    answered(r, idx, now);
    if (!c->active)
    {
      return;
    }
  }
  if ((tp->state != TP20_READY && tp->state != TP20_DONE) || !after(now, c->next_at))
  {
    return;
  }
  uint8_t q[2];
  if (!c->session)
  {
    q[0] = 0x10;
    q[1] = 0x89;
  }
  else
  {
    q[0] = 0x21;
    q[1] = idx == R32_ENGINE ? engine_group(c) : 3;
    c->group = q[1];
  }
  if (tp20_request(tp, q, 2, now))
  {
    c->service = q[0];
    if (idx == R32_CLUSTER && c->session)
    {
      c->next_at = now + CLUSTER_EVERY_MS;
    }
  }
}

bool r32_poll(r32_t *r, uint32_t now, tp20_frame_t *out)
{
  for (int i = 0; i < R32_CHANNELS; i++)
  {
    step(r, i, now);
    if (tp20_poll(&r->ch[i].tp, now, out))
    {
      return true;
    }
  }
  return false;
}

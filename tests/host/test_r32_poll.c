// Host tests of common/vag/r32_poll: tests/host/run.sh
// A simulated engine (0x01) and cluster (0x07) answer the channel frames of the poller,
// with group bytes from a scan of the Golf R32 (pican/obd-scan-01.txt).
#include "r32_poll.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int s_failed, s_test_failed;
#define CHECK(x) do { if (!(x)) { printf("    %s:%d: %s\n", __FILE__, __LINE__, #x); s_test_failed = 1; } } while (0)

// ---------------------------------------------------------------- the simulated modules
typedef struct {
  uint8_t module;
  bool silent;
  uint16_t to_us, from_us;
  uint8_t seq;
  int busy_group, busy_left;  // answer 7F 21 21 that many times to this group
  int reject_group;           // answer 7F 21 12
} sim_t;

#define LOG_MAX 20000
static struct { uint32_t t; tp20_frame_t f; } s_log[LOG_MAX];  // what the poller sent
static int s_log_n;
static struct { uint32_t t; tp20_frame_t f; } s_due[64];       // the answers on their way
static int s_due_n;
static sim_t s_sim[2];

static struct { char name[16]; float v; int n; } s_vals[16];
static int s_vals_n;

static void on_value(void *ctx, const char *name, float v)
{
  (void)ctx;
  for (int i = 0; i < s_vals_n; i++)
    if (strcmp(s_vals[i].name, name) == 0) { s_vals[i].v = v; s_vals[i].n++; return; }
  strcpy(s_vals[s_vals_n].name, name);
  s_vals[s_vals_n].v = v;
  s_vals[s_vals_n++].n = 1;
}

static int got(const char *name, float *v)
{
  for (int i = 0; i < s_vals_n; i++)
    if (strcmp(s_vals[i].name, name) == 0) { if (v) *v = s_vals[i].v; return s_vals[i].n; }
  return 0;
}

static void answer(uint32_t now, uint32_t id, int n, const uint8_t *d)
{
  s_due[s_due_n].t = now + 2;
  s_due[s_due_n].f.id = id;
  s_due[s_due_n].f.len = (uint8_t)n;
  memcpy(s_due[s_due_n].f.d, d, n);
  s_due_n++;
}

// A KWP message in packets without ACK (0x2_ ..., the last 0x3_).
static void message(sim_t *s, uint32_t now, const uint8_t *p, int n)
{
  uint8_t buf[64] = {(uint8_t)(n >> 8), (uint8_t)n};
  memcpy(buf + 2, p, n);
  for (int i = 0; i < n + 2; i += 7)
  {
    const int k = n + 2 - i < 7 ? n + 2 - i : 7;
    uint8_t d[8] = {(uint8_t)((i + 7 >= n + 2 ? 0x30 : 0x20) | s->seq)};
    memcpy(d + 1, buf + i, k);
    s->seq = (s->seq + 1) & 0x0F;
    answer(now, s->to_us, k + 1, d);
  }
}

static void group_answer(sim_t *s, uint32_t now, uint8_t g)
{
  static const uint8_t g1[] = {0x61, 1, 0x01, 200, 15, 0x05, 10, 179, 0x14, 100, 126, 0x14, 100, 125};
  static const uint8_t g4[] = {0x61, 4, 0x01, 200, 15, 0x15, 70, 189, 0x05, 10, 179, 0x05, 10, 133};
  static const uint8_t g5[] = {0x61, 5, 0x01, 200, 15, 0x21, 133, 20, 0x07, 125, 40, 0x25, 0, 5};
  static const uint8_t c3[] = {0x61, 3, 0x25, 0, 0, 0x25, 0, 0, 0x05, 10, 180, 0x25, 0, 0};
  const uint8_t no[] = {0x7F, 0x21, 0x12}, busy[] = {0x7F, 0x21, 0x21};
  if (g == s->busy_group && s->busy_left > 0) { s->busy_left--; message(s, now, busy, 3); return; }
  if (g == s->reject_group) { message(s, now, no, 3); return; }
  if (s->module == 0x01 && g == 1) message(s, now, g1, sizeof(g1));
  else if (s->module == 0x01 && g == 4) message(s, now, g4, sizeof(g4));
  else if (s->module == 0x01 && g == 5) message(s, now, g5, sizeof(g5));
  else if (s->module == 0x07 && g == 3) message(s, now, c3, sizeof(c3));
  else message(s, now, no, 3);
}

static void sim_take(uint32_t now, const tp20_frame_t *f)
{
  for (int i = 0; i < 2; i++)
  {
    sim_t *s = &s_sim[i];
    if (s->silent) continue;
    if (f->id == 0x200 && f->d[0] == s->module)
    {
      s->to_us = (uint16_t)(f->d[4] | (f->d[5] << 8));
      s->from_us = (uint16_t)(0x740 + s->module);
      const uint8_t d[7] = {0x00, 0xD0, (uint8_t)s->to_us, (uint8_t)(s->to_us >> 8), (uint8_t)s->from_us,
                            (uint8_t)(s->from_us >> 8), 0x01};
      answer(now, 0x200 + s->module, 7, d);
      s->seq = 0;
    }
    else if (s->from_us && f->id == s->from_us)
    {
      const uint8_t b0 = f->d[0];
      if (b0 == 0xA0 || b0 == 0xA3)
      {
        const uint8_t d[6] = {0xA1, 0x0F, 0x8A, 0xFF, 0x32, 0xFF};
        answer(now, s->to_us, 6, d);
      }
      else if ((b0 & 0xF0) == 0x10)
      {
        const uint8_t ack = (uint8_t)(0xB0 | ((b0 + 1) & 0x0F));
        answer(now, s->to_us, 1, &ack);
        if (f->d[3] == 0x10)
        {
          const uint8_t ok[] = {0x50, 0x89};
          message(s, now, ok, 2);
        }
        else if (f->d[3] == 0x21)
        {
          group_answer(s, now, f->d[4]);
        }
      }
    }
  }
}

static r32_t s_r;

static void reset(void)
{
  memset(s_sim, 0, sizeof(s_sim));
  s_sim[0].module = 0x01;
  s_sim[1].module = 0x07;
  s_sim[0].busy_group = s_sim[1].busy_group = -1;
  s_sim[0].reject_group = s_sim[1].reject_group = -1;
  s_log_n = s_due_n = s_vals_n = 0;
  r32_init(&s_r, on_value, NULL);
}

static void run(uint32_t from, uint32_t to)
{
  for (uint32_t now = from; now < to; now++)
  {
    for (int i = 0; i < s_due_n;)
    {
      if (s_due[i].t <= now)
      {
        const tp20_frame_t f = s_due[i].f;
        memmove(&s_due[i], &s_due[i + 1], sizeof(s_due[0]) * (--s_due_n - i));
        r32_rx(&s_r, &f, now);
      }
      else i++;
    }
    tp20_frame_t f;
    while (r32_poll(&s_r, now, &f))
    {
      if (s_log_n < LOG_MAX) { s_log[s_log_n].t = now; s_log[s_log_n].f = f; s_log_n++; }
      sim_take(now, &f);
    }
  }
}

// The groups the poller asked a module for, in order.
static int requests(uint8_t module, uint8_t *groups, uint32_t *times, int max)
{
  const uint16_t to = (uint16_t)(0x740 + module);
  int n = 0;
  for (int i = 0; i < s_log_n && n < max; i++)
  {
    const tp20_frame_t *f = &s_log[i].f;
    if (f->id == to && (f->d[0] & 0xF0) == 0x10 && f->len >= 5 && f->d[3] == 0x21)
    {
      if (groups) groups[n] = f->d[4];
      if (times) times[n] = s_log[i].t;
      n++;
    }
  }
  return n;
}

static int setups(uint8_t module, uint32_t *times, int max)
{
  int n = 0;
  for (int i = 0; i < s_log_n && n < max; i++)
    if (s_log[i].f.id == 0x200 && s_log[i].f.d[0] == module) { if (times) times[n] = s_log[i].t; n++; }
  return n;
}

// ---------------------------------------------------------------- tests
static void the_engine_reads_1_and_5_and_4_every_tenth_round(void)
{
  reset();
  run(0, 5000);
  uint8_t g[2000];
  const int n = requests(0x01, g, NULL, 2000);
  CHECK(n > 60);
  CHECK(g[0] == 1 && g[1] == 5 && g[2] == 4 && g[3] == 1 && g[4] == 5 && g[5] == 1);
  int ones = 0, fours = 0;
  for (int i = 0; i < n; i++) { ones += g[i] == 1; fours += g[i] == 4; }
  CHECK(fours >= ones / 10 && fours <= ones / 10 + 1);
}

static void the_values_reach_the_signals(void)
{
  reset();
  run(0, 3000);
  float v = 0;
  CHECK(got("rpm", &v) && fabsf(v - 600) < 0.01f);
  CHECK(got("coolant", &v) && fabsf(v - 79) < 0.01f);
  CHECK(got("speed", &v) && fabsf(v - 50) < 0.01f);
  CHECK(got("vbat", &v) && fabsf(v - 13.23f) < 0.01f);
  CHECK(got("iat", &v) && fabsf(v - 33) < 0.01f);
  CHECK(got("oil_temp", &v) && fabsf(v - 80) < 0.01f);
  CHECK(got("load", NULL) == 0);
}

static void the_cluster_is_asked_every_300_ms(void)
{
  reset();
  run(0, 5000);
  uint32_t t[100];
  const int n = requests(0x07, NULL, t, 100);
  CHECK(n >= 12 && n <= 17);
  for (int i = 1; i < n; i++) CHECK(t[i] - t[i - 1] >= 300 - 8);  // asked every 300 ms, sent up to T3 later
}

static void a_group_the_engine_does_not_have_is_skipped(void)
{
  reset();
  s_sim[0].reject_group = 4;
  run(0, 3000);
  CHECK(setups(0x01, NULL, 10) == 1);  // the channel stays open
  uint8_t g[2000];
  const int n = requests(0x01, g, NULL, 2000);
  CHECK(n > 30 && g[n - 1] != 0);
  CHECK(got("rpm", NULL) > 10);
}

static void a_busy_module_is_asked_again_later(void)
{
  reset();
  s_sim[0].busy_group = 1;
  s_sim[0].busy_left = 2;
  run(0, 2000);
  uint8_t g[200];
  uint32_t t[200];
  requests(0x01, g, t, 200);
  CHECK(g[0] == 1 && g[1] == 1 && g[2] == 1 && g[3] == 5);
  CHECK(t[1] - t[0] >= 300 && t[2] - t[1] >= 300);
  CHECK(got("rpm", NULL) > 0);
}

static void a_silent_cluster_does_not_stop_the_engine(void)
{
  reset();
  s_sim[1].silent = true;
  run(0, 10000);
  CHECK(got("rpm", NULL) > 100);
  CHECK(got("oil_temp", NULL) == 0);
  uint32_t t[20];
  const int n = setups(0x07, t, 20);
  CHECK(n >= 3);
  for (int i = 1; i < n; i++) CHECK(t[i] - t[i - 1] >= 2000 && t[i] - t[i - 1] <= 3100);
}

static void only_the_engine_and_the_cluster_are_asked_and_only_to_read(void)
{
  reset();
  s_sim[0].busy_group = 5;
  s_sim[0].busy_left = 1;
  s_sim[1].silent = true;
  run(0, 8000);
  for (int i = 0; i < s_log_n; i++)
  {
    const tp20_frame_t *f = &s_log[i].f;
    if (f->id == 0x200) { CHECK(f->d[0] == 0x01 || f->d[0] == 0x07); continue; }
    const uint8_t op = f->d[0] & 0xF0;
    if (op <= 0x30) CHECK(f->len >= 4 && (f->d[3] == 0x10 || f->d[3] == 0x21));  // data: KWP service
    else CHECK(op == 0xA0 || op == 0xB0);
  }
}

#define RUN(t) do { s_test_failed = 0; t(); printf("%s %s\n", s_test_failed ? "FAIL" : "ok  ", #t); s_failed += s_test_failed; } while (0)

int main(void)
{
  RUN(the_engine_reads_1_and_5_and_4_every_tenth_round);
  RUN(the_values_reach_the_signals);
  RUN(the_cluster_is_asked_every_300_ms);
  RUN(a_group_the_engine_does_not_have_is_skipped);
  RUN(a_busy_module_is_asked_again_later);
  RUN(a_silent_cluster_does_not_stop_the_engine);
  RUN(only_the_engine_and_the_cluster_are_asked_and_only_to_read);
  printf("%d failed\n", s_failed);
  return s_failed != 0;
}

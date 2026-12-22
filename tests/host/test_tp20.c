// Host tests of common/vag/tp20: tests/host/run.sh
// The engine of the test answers the setup with rx 0x300, tx 0x740.
#include "tp20.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static int s_failed, s_test_failed;
#define CHECK(x) do { if (!(x)) { printf("    %s:%d: %s\n", __FILE__, __LINE__, #x); s_test_failed = 1; } } while (0)

#define TX 0x740
#define RX 0x300

static tp20_frame_t frame(uint32_t id, int n, ...)
{
  tp20_frame_t f = {.id = id, .len = (uint8_t)n};
  va_list ap;
  va_start(ap, n);
  for (int i = 0; i < n; i++) f.d[i] = (uint8_t)va_arg(ap, int);
  va_end(ap);
  return f;
}

static void rx(tp20_t *c, uint32_t now, tp20_frame_t f) { tp20_rx(c, &f, now); }

static bool same(const tp20_frame_t *a, tp20_frame_t b)
{
  return a->id == b.id && a->len == b.len && memcmp(a->d, b.d, b.len) == 0;
}

// The one frame the channel sends at `now` (false if none, or more than one).
static bool sends(tp20_t *c, uint32_t now, tp20_frame_t want)
{
  tp20_frame_t f;
  if (!tp20_poll(c, now, &f)) return false;
  return same(&f, want);
}

static bool silent(tp20_t *c, uint32_t now)
{
  tp20_frame_t f;
  return !tp20_poll(c, now, &f);
}

static void open_ready(tp20_t *c)
{
  tp20_init(c, 0x01, 0x300);
  tp20_open(c, 0);
  tp20_frame_t f;
  tp20_poll(c, 0, &f);
  rx(c, 5, frame(0x201, 7, 0x00, 0xD0, 0x00, 0x03, 0x40, 0x07, 0x01));
  tp20_poll(c, 5, &f);
  rx(c, 10, frame(RX, 6, 0xA1, 0x0F, 0x8A, 0xFF, 0x32, 0xFF));
}

static void the_channel_is_set_up_as_pican_does_it(void)
{
  tp20_t c;
  tp20_init(&c, 0x01, 0x300);
  tp20_open(&c, 0);
  CHECK(sends(&c, 0, frame(0x200, 7, 0x01, 0xC0, 0x00, 0x10, 0x00, 0x03, 0x01)));
  CHECK(c.state == TP20_OPENING);
  rx(&c, 5, frame(0x201, 7, 0x00, 0xD0, 0x00, 0x03, 0x40, 0x07, 0x01));
  CHECK(c.rx_id == RX && c.tx_id == TX);
  CHECK(sends(&c, 5, frame(TX, 6, 0xA0, 0x0F, 0x8A, 0xFF, 0x32, 0xFF)));
  CHECK(c.state == TP20_PARAMS);
  rx(&c, 10, frame(RX, 6, 0xA1, 0x0F, 0x8A, 0xFF, 0x32, 0xFF));
  CHECK(c.state == TP20_READY);
  CHECK(c.t3 == 8);  // 0x32: 50 x 0.1 ms, plus 3 ms
}

static void t3_comes_from_the_a1_of_the_module(void)
{
  tp20_t c;
  tp20_init(&c, 0x02, 0x302);
  tp20_open(&c, 0);
  tp20_frame_t f;
  tp20_poll(&c, 0, &f);
  rx(&c, 5, frame(0x202, 7, 0x00, 0xD0, 0x02, 0x03, 0x41, 0x07, 0x01));
  tp20_poll(&c, 5, &f);
  rx(&c, 10, frame(0x302, 6, 0xA1, 0x0F, 0x8A, 0xFF, 0x54, 0xFF));
  CHECK(c.t3 == 23);  // 0x54: 20 x 1 ms, plus 3 ms (the DSG)
}

static void a_refused_setup_fails(void)
{
  tp20_t c;
  tp20_init(&c, 0x01, 0x300);
  tp20_open(&c, 0);
  tp20_frame_t f;
  tp20_poll(&c, 0, &f);
  rx(&c, 5, frame(0x201, 7, 0x00, 0xD8, 0x00, 0x03, 0x40, 0x07, 0x01));
  CHECK(c.state == TP20_FAILED);
}

static void no_answer_to_the_setup_fails_after_a_second(void)
{
  tp20_t c;
  tp20_init(&c, 0x07, 0x303);
  tp20_open(&c, 0);
  tp20_frame_t f;
  tp20_poll(&c, 0, &f);
  CHECK(silent(&c, 999) && c.state == TP20_OPENING);
  tp20_poll(&c, 1001, &f);
  CHECK(c.state == TP20_FAILED);
}

static void a_request_is_one_packet_waiting_for_an_ack(void)
{
  tp20_t c;
  open_ready(&c);
  const uint8_t q[] = {0x21, 0x01};
  CHECK(tp20_request(&c, q, 2, 100));
  CHECK(sends(&c, 100, frame(TX, 5, 0x10, 0x00, 0x02, 0x21, 0x01)));
  CHECK(c.state == TP20_BUSY);
  CHECK(!tp20_request(&c, q, 2, 101));  // one at a time
}

static void an_answer_in_three_packets_is_put_together(void)
{
  tp20_t c;
  open_ready(&c);
  const uint8_t q[] = {0x21, 0x01};
  tp20_request(&c, q, 2, 100);
  tp20_frame_t f;
  tp20_poll(&c, 100, &f);
  rx(&c, 105, frame(RX, 1, 0xB1));
  rx(&c, 110, frame(RX, 8, 0x20, 0x00, 0x0E, 0x61, 0x01, 0x01, 0xC8, 0x0F));
  rx(&c, 111, frame(RX, 8, 0x21, 0x05, 0x0A, 0xB3, 0x14, 0x64, 0x7E, 0x14));
  CHECK(silent(&c, 111));
  rx(&c, 112, frame(RX, 3, 0x12, 0x64, 0x7D));
  CHECK(sends(&c, 112, frame(TX, 1, 0xB3)));
  CHECK(c.state == TP20_DONE);
  int n = 0;
  const uint8_t *r = tp20_response(&c, &n);
  const uint8_t want[] = {0x61, 0x01, 0x01, 0xC8, 0x0F, 0x05, 0x0A, 0xB3, 0x14, 0x64, 0x7E, 0x14, 0x64, 0x7D};
  CHECK(n == (int)sizeof(want) && memcmp(r, want, sizeof(want)) == 0);
}

static void packets_that_want_an_ack_get_one_each(void)
{
  tp20_t c;
  open_ready(&c);
  const uint8_t q[] = {0x10, 0x89};
  tp20_request(&c, q, 2, 100);
  tp20_frame_t f;
  tp20_poll(&c, 100, &f);
  rx(&c, 105, frame(RX, 1, 0xB1));
  rx(&c, 110, frame(RX, 4, 0x00, 0x00, 0x02, 0x50));
  CHECK(sends(&c, 120, frame(TX, 1, 0xB1)));
  rx(&c, 130, frame(RX, 2, 0x11, 0x89));
  CHECK(sends(&c, 140, frame(TX, 1, 0xB2)));
  CHECK(c.state == TP20_DONE);
}

static void a3_of_the_module_is_answered_in_the_middle_of_an_answer(void)
{
  tp20_t c;
  open_ready(&c);
  const uint8_t q[] = {0x21, 0x01};
  tp20_request(&c, q, 2, 100);
  tp20_frame_t f;
  tp20_poll(&c, 100, &f);
  rx(&c, 105, frame(RX, 1, 0xB1));
  rx(&c, 110, frame(RX, 8, 0x20, 0x00, 0x04, 0x61, 0x01, 0x01, 0xC8, 0x0F));
  rx(&c, 111, frame(RX, 1, 0xA3));
  CHECK(sends(&c, 120, frame(TX, 6, 0xA1, 0x0F, 0x8A, 0xFF, 0x32, 0xFF)));
  CHECK(c.state == TP20_BUSY);
  rx(&c, 125, frame(RX, 1, 0x31));  // the last packet, no data left
  CHECK(c.state == TP20_DONE);
}

static void a_late_a1_while_waiting_for_the_ack_is_ignored(void)
{
  tp20_t c;
  open_ready(&c);
  const uint8_t q[] = {0x21, 0x01};
  tp20_request(&c, q, 2, 100);
  tp20_frame_t f;
  tp20_poll(&c, 100, &f);
  rx(&c, 102, frame(RX, 6, 0xA1, 0x0F, 0x8A, 0xFF, 0x32, 0xFF));
  CHECK(c.state == TP20_BUSY);
  rx(&c, 105, frame(RX, 1, 0xB1));
  CHECK(c.state == TP20_BUSY && !c.wait_ack);
}

static void an_ack_with_the_number_of_our_packet_asks_for_it_again(void)
{
  tp20_t c;
  open_ready(&c);
  const uint8_t q[] = {0x21, 0x03};
  tp20_request(&c, q, 2, 100);
  tp20_frame_t f;
  tp20_poll(&c, 100, &f);
  uint32_t t = 105;
  for (int i = 0; i < 5; i++)
  {
    rx(&c, t, frame(RX, 1, 0x90));  // "not taken": the number of the packet we sent (0)
    CHECK(silent(&c, t + 40));
    CHECK(sends(&c, t + 50, frame(TX, 5, 0x10, 0x00, 0x02, 0x21, 0x03)));
    t += 60;
  }
  rx(&c, t, frame(RX, 1, 0x90));
  CHECK(c.state == TP20_FAILED);
}

static void not_ready_after_the_last_packet_means_taken(void)
{
  tp20_t c;
  open_ready(&c);
  const uint8_t q[] = {0x21, 0x01};
  tp20_request(&c, q, 2, 100);
  tp20_frame_t f;
  tp20_poll(&c, 100, &f);
  rx(&c, 105, frame(RX, 1, 0x91));
  CHECK(c.state == TP20_BUSY && !c.wait_ack);
  CHECK(silent(&c, 200));
}

static void a8_from_the_module_fails_the_channel(void)
{
  tp20_t c;
  open_ready(&c);
  rx(&c, 50, frame(RX, 1, 0xA8));
  CHECK(c.state == TP20_FAILED);
}

static void silence_instead_of_the_ack_fails_and_closes(void)
{
  tp20_t c;
  open_ready(&c);
  const uint8_t q[] = {0x21, 0x01};
  tp20_request(&c, q, 2, 100);
  tp20_frame_t f;
  tp20_poll(&c, 100, &f);
  CHECK(silent(&c, 599) && c.state == TP20_BUSY);
  CHECK(sends(&c, 601, frame(TX, 1, 0xA8)));
  CHECK(c.state == TP20_FAILED);
}

static void an_idle_channel_is_kept_alive(void)
{
  tp20_t c;
  open_ready(&c);  // the last frame we sent (A0) went at 5
  CHECK(silent(&c, 1000));
  CHECK(sends(&c, 1005, frame(TX, 1, 0xA3)));
  rx(&c, 1010, frame(RX, 6, 0xA1, 0x0F, 0x8A, 0xFF, 0x32, 0xFF));
  CHECK(c.state == TP20_READY && !c.ka_pending);
  CHECK(sends(&c, 2010, frame(TX, 1, 0xA3)));
  tp20_frame_t f;
  tp20_poll(&c, 2511, &f);  // no A1 to this one
  CHECK(c.state == TP20_FAILED);
}

static void a_continued_message_is_glued_to_the_first(void)
{
  tp20_t c;
  open_ready(&c);
  const uint8_t q[] = {0x18, 0x02, 0xFF, 0x00};
  tp20_request(&c, q, 4, 100);
  tp20_frame_t f;
  tp20_poll(&c, 100, &f);
  rx(&c, 105, frame(RX, 1, 0xB1));
  rx(&c, 110, frame(RX, 5, 0x30, 0x80, 0x02, 0x58, 0x03));  // bit 15: more to come
  CHECK(c.state == TP20_BUSY);
  rx(&c, 115, frame(RX, 7, 0x31, 0x00, 0x04, 0x58, 0xAA, 0xBB, 0xCC));
  CHECK(c.state == TP20_DONE);
  int n = 0;
  const uint8_t *r = tp20_response(&c, &n);
  const uint8_t want[] = {0x58, 0x03, 0xAA, 0xBB, 0xCC};
  CHECK(n == 5 && memcmp(r, want, 5) == 0);
}

static void wait_for_the_answer_is_skipped(void)
{
  tp20_t c;
  open_ready(&c);
  const uint8_t q[] = {0x21, 0x01};
  tp20_request(&c, q, 2, 100);
  tp20_frame_t f;
  tp20_poll(&c, 100, &f);
  rx(&c, 105, frame(RX, 1, 0xB1));
  rx(&c, 110, frame(RX, 6, 0x30, 0x00, 0x03, 0x7F, 0x21, 0x78));
  CHECK(c.state == TP20_BUSY);
  rx(&c, 1500, frame(RX, 5, 0x31, 0x00, 0x02, 0x61, 0x01));
  int n = 0;
  const uint8_t *r = tp20_response(&c, &n);
  CHECK(c.state == TP20_DONE && n == 2 && r[0] == 0x61);
}

static void frames_keep_the_t3_gap(void)
{
  tp20_t c;
  open_ready(&c);
  const uint8_t q[] = {0x21, 0x01};
  tp20_request(&c, q, 2, 100);
  tp20_frame_t f;
  tp20_poll(&c, 100, &f);
  rx(&c, 102, frame(RX, 1, 0xA3));        // A1 is due, but T3 (8 ms) after our last frame
  CHECK(silent(&c, 107));
  CHECK(sends(&c, 108, frame(TX, 6, 0xA1, 0x0F, 0x8A, 0xFF, 0x32, 0xFF)));
}

static void frames_of_other_ids_are_ignored(void)
{
  tp20_t c;
  open_ready(&c);
  rx(&c, 50, frame(0x303, 1, 0xA8));
  rx(&c, 50, frame(0x207, 7, 0x00, 0xD0, 0x00, 0x03, 0x40, 0x07, 0x01));
  CHECK(c.state == TP20_READY);
}

#define RUN(t) do { s_test_failed = 0; t(); printf("%s %s\n", s_test_failed ? "FAIL" : "ok  ", #t); s_failed += s_test_failed; } while (0)

int main(void)
{
  RUN(the_channel_is_set_up_as_pican_does_it);
  RUN(t3_comes_from_the_a1_of_the_module);
  RUN(a_refused_setup_fails);
  RUN(no_answer_to_the_setup_fails_after_a_second);
  RUN(a_request_is_one_packet_waiting_for_an_ack);
  RUN(an_answer_in_three_packets_is_put_together);
  RUN(packets_that_want_an_ack_get_one_each);
  RUN(a3_of_the_module_is_answered_in_the_middle_of_an_answer);
  RUN(a_late_a1_while_waiting_for_the_ack_is_ignored);
  RUN(an_ack_with_the_number_of_our_packet_asks_for_it_again);
  RUN(not_ready_after_the_last_packet_means_taken);
  RUN(a8_from_the_module_fails_the_channel);
  RUN(silence_instead_of_the_ack_fails_and_closes);
  RUN(an_idle_channel_is_kept_alive);
  RUN(a_continued_message_is_glued_to_the_first);
  RUN(wait_for_the_answer_is_skipped);
  RUN(frames_keep_the_t3_gap);
  RUN(frames_of_other_ids_are_ignored);
  printf("%d failed\n", s_failed);
  return s_failed != 0;
}

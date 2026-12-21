// Host tests of tasks/logger/logger_logic: tests/host/run.sh
#include "logger_logic.h"

#include <stdio.h>

static int s_failed, s_test_failed;
#define CHECK(x) do { if (!(x)) { printf("    %s:%d: %s\n", __FILE__, __LINE__, #x); s_test_failed = 1; } } while (0)

static const lnd_trig_cfg_t AUTO = {LND_TRIG_BOOT, false, 0, 0};
static const lnd_trig_cfg_t OFF = {LND_TRIG_MANUAL, false, 0, 0};

static lnd_trig_act_t step(lnd_trig_t *t, const lnd_trig_cfg_t *c, bool card) { return lnd_trig_step(t, c, card, false, 0, false, false, 0); }

static void a_card_starts_the_recording(void)
{
  lnd_trig_t t = {0};
  CHECK(step(&t, &AUTO, false) == LND_TRIG_NONE);
  CHECK(step(&t, &AUTO, true) == LND_TRIG_START);
  CHECK(step(&t, &AUTO, true) == LND_TRIG_NONE);
}

static void a_card_does_nothing_when_logging_is_off(void)
{
  lnd_trig_t t = {0};
  CHECK(step(&t, &OFF, true) == LND_TRIG_NONE);
}

static void a_card_put_in_again_starts_a_new_recording(void)
{
  lnd_trig_t t = {0};
  CHECK(step(&t, &AUTO, true) == LND_TRIG_START);
  CHECK(step(&t, &AUTO, false) == LND_TRIG_STOP);
  CHECK(step(&t, &AUTO, false) == LND_TRIG_NONE);
  CHECK(step(&t, &AUTO, true) == LND_TRIG_START);
}

static void a_write_error_then_the_card_back_starts_again(void)
{
  lnd_trig_t t = {0};
  CHECK(step(&t, &AUTO, true) == LND_TRIG_START);
  lnd_trig_forced_stop(&t);
  CHECK(step(&t, &AUTO, false) == LND_TRIG_NONE);
  CHECK(step(&t, &AUTO, true) == LND_TRIG_START);
}

static void a_full_card_is_not_tried_again_and_again(void)
{
  lnd_trig_t t = {0};
  CHECK(step(&t, &AUTO, true) == LND_TRIG_START);
  lnd_trig_forced_stop(&t);  // the card stays in
  CHECK(step(&t, &AUTO, true) == LND_TRIG_NONE);
}

static void stopped_by_hand_stays_stopped(void)
{
  lnd_trig_t t = {0};
  CHECK(step(&t, &AUTO, true) == LND_TRIG_START);
  CHECK(lnd_trig_step(&t, &AUTO, true, false, 0, false, true, 0) == LND_TRIG_STOP);
  CHECK(step(&t, &AUTO, true) == LND_TRIG_NONE);
}

#define RUN(t) do { s_test_failed = 0; t(); printf("%s %s\n", s_test_failed ? "FAIL" : "ok  ", #t); s_failed += s_test_failed; } while (0)

int main(void)
{
  RUN(a_card_starts_the_recording);
  RUN(a_card_does_nothing_when_logging_is_off);
  RUN(a_card_put_in_again_starts_a_new_recording);
  RUN(a_write_error_then_the_card_back_starts_again);
  RUN(a_full_card_is_not_tried_again_and_again);
  RUN(stopped_by_hand_stays_stopped);
  printf("%d failed\n", s_failed);
  return s_failed != 0;
}

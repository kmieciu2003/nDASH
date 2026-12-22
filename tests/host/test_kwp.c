// Host tests of common/vag/kwp: tests/host/run.sh
// The bytes come from a scan of the engine of the Golf R32 (pican/obd-scan-01.txt).
#include "kwp.h"

#include <math.h>
#include <stdio.h>

static int s_failed, s_test_failed;
#define CHECK(x) do { if (!(x)) { printf("    %s:%d: %s\n", __FILE__, __LINE__, #x); s_test_failed = 1; } } while (0)

static bool near(float a, float b) { return fabsf(a - b) < 0.01f; }

static float dec(uint8_t f, uint8_t a, uint8_t b)
{
  float v = NAN;
  return kwp_decode(f, a, b, &v) ? v : NAN;
}

static void formulas_give_the_values_vcds_shows(void)
{
  CHECK(near(dec(0x01, 200, 15), 600));      // rpm
  CHECK(near(dec(0x05, 10, 179), 79));       // coolant, °C
  CHECK(near(dec(0x05, 10, 133), 33));       // intake, °C
  CHECK(near(dec(0x15, 70, 189), 13.23f));   // voltage
  CHECK(near(dec(0x07, 125, 0), 0));         // speed
  CHECK(near(dec(0x21, 133, 20), 15.04f));   // load, %
  CHECK(near(dec(0x14, 100, 126), -1.5625f));
  CHECK(near(dec(0x1A, 0, 66), 66));
  CHECK(near(dec(0x12, 250, 32), 320));      // mbar
  CHECK(near(dec(0x36, 67, 54), 17206));
}

static void an_unknown_formula_or_text_gives_no_value(void)
{
  float v = 1;
  CHECK(!kwp_decode(0x25, 0, 5, &v));
  CHECK(!kwp_decode(0x11, 'T', 'T', &v));
  CHECK(near(dec(0x21, 0, 10), 0));          // a = 0 does not divide by zero
}

static void a_group_answer_splits_into_fields(void)
{
  const uint8_t r[] = {0x61, 0x01, 0x01, 0xC8, 0x0F, 0x05, 0x0A, 0xB3, 0x14, 0x64, 0x7E, 0x14, 0x64, 0x7D};
  kwp_field_t f[4];
  CHECK(kwp_parse_group(r, sizeof(r), 1, f, 4) == 4);
  CHECK(f[0].ok && near(f[0].v, 600));
  CHECK(f[1].ok && near(f[1].v, 79));
  CHECK(f[3].f == 0x14 && f[3].a == 0x64 && f[3].b == 0x7D);
  CHECK(kwp_parse_group(r, sizeof(r), 2, f, 4) == -1);  // another group
  CHECK(kwp_parse_group(r, sizeof(r), 1, f, 2) == 2);   // no more than fits
  const uint8_t no[] = {0x7F, 0x21, 0x12};
  CHECK(kwp_parse_group(no, sizeof(no), 1, f, 4) == -1);
}

static void answers_are_classified(void)
{
  const uint8_t wait[] = {0x7F, 0x21, 0x78}, busy[] = {0x7F, 0x21, 0x21}, rej[] = {0x7F, 0x21, 0x12};
  const uint8_t session[] = {0x50, 0x89}, group[] = {0x61, 0x01}, odd[] = {0x55};
  CHECK(kwp_classify(wait, 3, 0x21) == KWP_WAIT);
  CHECK(kwp_classify(busy, 3, 0x21) == KWP_BUSY);
  CHECK(kwp_classify(rej, 3, 0x21) == KWP_REJECT);
  CHECK(kwp_classify(session, 2, 0x10) == KWP_OK);
  CHECK(kwp_classify(group, 2, 0x21) == KWP_OK);
  CHECK(kwp_classify(odd, 1, 0x21) == KWP_BAD);
  CHECK(kwp_classify(odd, 0, 0x21) == KWP_BAD);
}

#define RUN(t) do { s_test_failed = 0; t(); printf("%s %s\n", s_test_failed ? "FAIL" : "ok  ", #t); s_failed += s_test_failed; } while (0)

int main(void)
{
  RUN(formulas_give_the_values_vcds_shows);
  RUN(an_unknown_formula_or_text_gives_no_value);
  RUN(a_group_answer_splits_into_fields);
  RUN(answers_are_classified);
  printf("%d failed\n", s_failed);
  return s_failed != 0;
}

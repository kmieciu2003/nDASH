// Host tests of common/pick: tests/host/run.sh
#include "pick.h"

#include <stdio.h>
#include <string.h>

static int s_failed, s_test_failed;
#define CHECK(x) do { if (!(x)) { printf("    %s:%d: %s\n", __FILE__, __LINE__, #x); s_test_failed = 1; } } while (0)

static bool exists(const char *s) { return strcmp(s, "rpm") == 0 || strcmp(s, "egt1") == 0; }
static bool is(const lnd_pick_config_t *c, int slot, const char *want)
{
  return strcmp(lnd_pick_get(c, slot, "layout", exists), want) == 0;
}

static void nothing_picked_shows_the_signal_of_the_layout(void)
{
  lnd_pick_config_t c;
  memset(&c, 0x55, sizeof(c));
  lnd_pick_load(&c, NULL, 0);
  for (int s = 1; s <= LND_PICK_SLOTS; s++) CHECK(is(&c, s, "layout"));
}

static void a_picked_signal_belongs_to_its_slot_only(void)
{
  lnd_pick_config_t c = {0};
  lnd_pick_load(&c, NULL, 0);
  lnd_pick_set(&c, 6, "egt1");
  CHECK(is(&c, 6, "egt1"));
  CHECK(is(&c, 5, "layout"));
}

static void a_signal_that_is_gone_gives_the_one_of_the_layout(void)
{
  lnd_pick_config_t c = {0};
  lnd_pick_load(&c, NULL, 0);
  lnd_pick_set(&c, 1, "removed");
  CHECK(is(&c, 1, "layout"));
}

static void a_slot_out_of_range_is_harmless(void)
{
  lnd_pick_config_t c = {0};
  lnd_pick_load(&c, NULL, 0);
  lnd_pick_set(&c, 0, "rpm");
  lnd_pick_set(&c, LND_PICK_SLOTS + 1, "rpm");
  CHECK(is(&c, 0, "layout"));
  CHECK(is(&c, LND_PICK_SLOTS + 1, "layout"));
  CHECK(is(&c, 1, "layout"));
}

static void stored_picks_come_back(void)
{
  lnd_pick_config_t a = {0}, b = {0};
  lnd_pick_load(&a, NULL, 0);
  lnd_pick_set(&a, 2, "rpm");
  lnd_pick_load(&b, &a, sizeof(a));
  CHECK(is(&b, 2, "rpm"));
}

static void damaged_picks_are_ignored(void)
{
  lnd_pick_config_t a = {0}, b = {0};
  lnd_pick_load(&a, NULL, 0);
  lnd_pick_set(&a, 2, "rpm");
  lnd_pick_load(&b, &a, sizeof(a) - 1);
  CHECK(is(&b, 2, "layout"));
  a.version = 77;
  lnd_pick_load(&b, &a, sizeof(a));
  CHECK(is(&b, 2, "layout"));
  a.version = LND_PICK_VERSION;
  memset(a.signal[0], 'x', LND_PICK_NAME_LEN);  // no end of the string
  lnd_pick_load(&b, &a, sizeof(a));
  CHECK(strlen(b.signal[0]) < LND_PICK_NAME_LEN);
}

static void pages(void)
{
  CHECK(lnd_pick_pages(1) == 1);
  CHECK(lnd_pick_pages(20) == 1);
  CHECK(lnd_pick_pages(21) == 2);
  CHECK(lnd_pick_pages(32) == 2);
}

static void a_tap_hits_the_cell_under_the_finger(void)
{
  CHECK(lnd_pick_hit(10, 90, 0, 32) == 0);
  CHECK(lnd_pick_hit(790, 90, 0, 32) == 3);
  CHECK(lnd_pick_hit(10, 90 + LND_PICK_CELL_H, 0, 32) == 4);
  CHECK(lnd_pick_hit(790, 470, 0, 32) == 19);
  CHECK(lnd_pick_hit(10, 90, 1, 32) == 20);
}

static void an_empty_cell_is_nothing(void)
{
  CHECK(lnd_pick_hit(790, 470, 1, 32) == LND_PICK_NONE);
  CHECK(lnd_pick_hit(10, 479, 0, 32) == 16 || lnd_pick_hit(10, 479, 0, 32) == LND_PICK_NONE);
  CHECK(lnd_pick_hit(-5, 90, 0, 32) == LND_PICK_NONE);
  CHECK(lnd_pick_hit(800, 90, 0, 32) == LND_PICK_NONE);
}

static void the_header_has_next_and_cancel(void)
{
  CHECK(lnd_pick_hit(700, 40, 0, 32) == LND_PICK_CANCEL);
  CHECK(lnd_pick_hit(500, 40, 0, 32) == LND_PICK_NEXT);
  CHECK(lnd_pick_hit(500, 40, 0, 12) == LND_PICK_NONE);  // one page only
  CHECK(lnd_pick_hit(100, 40, 0, 32) == LND_PICK_NONE);
}

#define RUN(t) do { s_test_failed = 0; t(); printf("%s %s\n", s_test_failed ? "FAIL" : "ok  ", #t); s_failed += s_test_failed; } while (0)

int main(void)
{
  RUN(nothing_picked_shows_the_signal_of_the_layout);
  RUN(a_picked_signal_belongs_to_its_slot_only);
  RUN(a_signal_that_is_gone_gives_the_one_of_the_layout);
  RUN(a_slot_out_of_range_is_harmless);
  RUN(stored_picks_come_back);
  RUN(damaged_picks_are_ignored);
  RUN(pages);
  RUN(a_tap_hits_the_cell_under_the_finger);
  RUN(an_empty_cell_is_nothing);
  RUN(the_header_has_next_and_cancel);
  printf("%d failed\n", s_failed);
  return s_failed != 0;
}

// Host tests of common/alarm: tests/host/run.sh
#include "alarm.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int s_failed, s_line_failed;
#define CHECK(x) do { if (!(x)) { printf("    %s:%d: %s\n", __FILE__, __LINE__, #x); s_line_failed = 1; } } while (0)

static struct { const char *name; float v; } s_sig[8];
static int s_n;

static void put(const char *name, float v)
{
  for (int i = 0; i < s_n; i++)
  {
    if (strcmp(s_sig[i].name, name) == 0) { s_sig[i].v = v; return; }
  }
  s_sig[s_n].name = name;
  s_sig[s_n++].v = v;
}

static bool get(const char *name, float *out)
{
  for (int i = 0; i < s_n; i++)
  {
    if (strcmp(s_sig[i].name, name) == 0) { *out = s_sig[i].v; return true; }
  }
  return false;
}

static const lnd_alarm_rule_t HOT = {"coolant", NAN, 105, 2, NULL, 0, 1, 70, 130};
static const lnd_alarm_rule_t OIL = {"oil_press", 100, NAN, 10, "rpm", 2000, 10, 20, 500};

static bool step(lnd_alarm_state_t *st, const lnd_alarm_rule_t *r)
{
  lnd_alarm_config_t c = {.enabled = true, .on = {true}, .limit = {isnan(r->low) ? r->high : r->low}};
  lnd_alarm_update(st, r, &c, 1, get);
  return st->active[0];
}

static void high_limit_is_exclusive(void)
{
  lnd_alarm_state_t st = {0};
  put("coolant", 105);
  CHECK(!step(&st, &HOT));
  put("coolant", 105.5f);
  CHECK(step(&st, &HOT));
}

static void high_alarm_lasts_until_below_the_hysteresis(void)
{
  lnd_alarm_state_t st = {0};
  put("coolant", 106);
  CHECK(step(&st, &HOT));
  put("coolant", 104);
  CHECK(step(&st, &HOT));
  put("coolant", 102.9f);
  CHECK(!step(&st, &HOT));
  put("coolant", 104);
  CHECK(!step(&st, &HOT));
}

static void low_alarm_lasts_until_above_the_hysteresis(void)
{
  lnd_alarm_state_t st = {0};
  put("rpm", 3000);
  put("oil_press", 99);
  CHECK(step(&st, &OIL));
  put("oil_press", 105);
  CHECK(step(&st, &OIL));
  put("oil_press", 111);
  CHECK(!step(&st, &OIL));
}

static void condition_not_met_is_silent(void)
{
  lnd_alarm_state_t st = {0};
  put("oil_press", 50);
  put("rpm", 900);
  CHECK(!step(&st, &OIL));
  put("rpm", 2500);
  CHECK(step(&st, &OIL));
  put("rpm", 900);
  CHECK(!step(&st, &OIL));
}

static void condition_without_data_is_silent(void)
{
  lnd_alarm_state_t st = {0};
  put("oil_press", 50);
  CHECK(!step(&st, &OIL));
  put("rpm", 2500);
  CHECK(step(&st, &OIL));
}

static void lost_signal_ends_the_alarm(void)
{
  lnd_alarm_state_t st = {0};
  put("coolant", 120);
  CHECK(step(&st, &HOT));
  s_n = 0;
  CHECK(!step(&st, &HOT));
}

static void nan_value_is_no_data(void)
{
  lnd_alarm_state_t st = {0};
  put("coolant", 120);
  CHECK(step(&st, &HOT));
  put("coolant", NAN);
  CHECK(!step(&st, &HOT));
}

static void several_alarms_take_turns(void)
{
  lnd_alarm_state_t st = {0};
  CHECK(lnd_alarm_shown(&st, 4, 0) == -1);
  st.active[1] = st.active[3] = true;
  const int a = lnd_alarm_shown(&st, 4, 0), b = lnd_alarm_shown(&st, 4, LND_ALARM_ROTATE_MS);
  CHECK(a == 1);
  CHECK(b == 3);
  CHECK(lnd_alarm_shown(&st, 4, LND_ALARM_ROTATE_MS - 1) == a);
  CHECK(lnd_alarm_shown(&st, 4, 2 * LND_ALARM_ROTATE_MS) == a);
}

static bool default_alarm(const char *signal)
{
  lnd_alarm_state_t st = {0};
  lnd_alarm_config_t c = {0};
  lnd_alarm_config_default(&c, lnd_alarm_defaults, lnd_alarm_default_count);
  lnd_alarm_update(&st, lnd_alarm_defaults, &c, lnd_alarm_default_count, get);
  for (int i = 0; i < lnd_alarm_default_count; i++)
  {
    if (st.active[i] && strcmp(lnd_alarm_defaults[i].signal, signal) == 0) return true;
  }
  return false;
}

static void defaults_match_the_design(void)
{
  CHECK(lnd_alarm_default_count <= LND_ALARM_MAX_RULES);
  put("rpm", 3000);
  put("map", 180);
  put("coolant", 90); put("oil_press", 400); put("oil_temp", 100); put("vbat", 13.8f); put("afr", 12);
  CHECK(!default_alarm("coolant") && !default_alarm("oil_press") && !default_alarm("oil_temp") &&
        !default_alarm("vbat") && !default_alarm("afr"));
  put("coolant", 106); put("oil_press", 90); put("oil_temp", 131); put("vbat", 11.9f); put("afr", 15);
  CHECK(default_alarm("coolant"));
  CHECK(default_alarm("oil_press"));
  CHECK(default_alarm("oil_temp"));
  CHECK(default_alarm("vbat"));
  CHECK(default_alarm("afr"));
  put("rpm", 900);
  put("map", 40);
  CHECK(!default_alarm("oil_press"));
  CHECK(!default_alarm("afr"));
}

static const lnd_alarm_rule_t TWO[] = {
    {"oil_press", 100, NAN, 10, NULL, 0, 10, 20, 500},
    {"coolant", NAN, 105, 2, NULL, 0, 1, 70, 130},
};

static bool near(float a, float b) { return fabsf(a - b) < 0.001f; }

static void the_driver_switches_one_alarm_off(void)
{
  lnd_alarm_state_t st = {0};
  lnd_alarm_config_t c = {0};
  lnd_alarm_config_default(&c, TWO, 2);
  put("oil_press", 50);
  put("coolant", 120);
  lnd_alarm_update(&st, TWO, &c, 2, get);
  CHECK(st.active[0] && st.active[1]);
  c.on[1] = false;
  lnd_alarm_update(&st, TWO, &c, 2, get);
  CHECK(st.active[0] && !st.active[1]);
}

static void the_driver_switches_all_alarms_off(void)
{
  lnd_alarm_state_t st = {0};
  lnd_alarm_config_t c = {0};
  lnd_alarm_config_default(&c, TWO, 2);
  put("coolant", 120);
  lnd_alarm_update(&st, TWO, &c, 2, get);
  CHECK(st.active[1]);
  c.enabled = false;
  lnd_alarm_update(&st, TWO, &c, 2, get);
  CHECK(!st.active[1]);
}

static void the_limit_of_the_driver_replaces_the_built_in_one(void)
{
  lnd_alarm_state_t st = {0};
  lnd_alarm_config_t c = {0};
  lnd_alarm_config_default(&c, TWO, 2);
  c.limit[0] = 200;
  c.limit[1] = 90;
  put("oil_press", 150);
  put("coolant", 95);
  lnd_alarm_update(&st, TWO, &c, 2, get);
  CHECK(st.active[0]);
  CHECK(st.active[1]);
}

static void a_step_moves_the_limit_and_stops_at_the_ends(void)
{
  lnd_alarm_config_t c = {0};
  lnd_alarm_config_default(&c, TWO, 2);
  lnd_alarm_config_step(&c, TWO, 0, 1);
  CHECK(near(c.limit[0], 110));
  lnd_alarm_config_step(&c, TWO, 1, -1);
  CHECK(near(c.limit[1], 104));
  for (int i = 0; i < 100; i++) lnd_alarm_config_step(&c, TWO, 0, -1);
  CHECK(near(c.limit[0], 20));
  for (int i = 0; i < 100; i++) lnd_alarm_config_step(&c, TWO, 1, 1);
  CHECK(near(c.limit[1], 130));
}

static void many_small_steps_do_not_drift(void)
{
  static const lnd_alarm_rule_t bat = {"vbat", 12, NAN, 0.2f, NULL, 0, 0.1f, 9, 14};
  lnd_alarm_config_t c = {0};
  lnd_alarm_config_default(&c, &bat, 1);
  for (int k = 0; k < 50; k++)
  {
    for (int i = 0; i < 15; i++) lnd_alarm_config_step(&c, &bat, 0, 1);
    for (int i = 0; i < 15; i++) lnd_alarm_config_step(&c, &bat, 0, -1);
  }
  CHECK(near(c.limit[0], 12));
}

static void stored_settings_come_back(void)
{
  lnd_alarm_config_t c = {0}, r = {0};
  lnd_alarm_blob_t b = {0};
  lnd_alarm_config_default(&c, TWO, 2);
  c.enabled = false;
  c.on[0] = false;
  c.limit[1] = 98;
  lnd_alarm_config_pack(&c, TWO, 2, &b);
  lnd_alarm_config_unpack(&r, TWO, 2, &b, sizeof(b));
  CHECK(!r.enabled && !r.on[0] && r.on[1]);
  CHECK(near(r.limit[0], 100) && near(r.limit[1], 98));
}

static void stored_settings_follow_the_signal_not_the_index(void)
{
  const lnd_alarm_rule_t swapped[] = {TWO[1], TWO[0]};
  lnd_alarm_config_t c = {0}, r = {0};
  lnd_alarm_blob_t b = {0};
  lnd_alarm_config_default(&c, TWO, 2);
  c.limit[1] = 98;
  lnd_alarm_config_pack(&c, TWO, 2, &b);
  lnd_alarm_config_unpack(&r, swapped, 2, &b, sizeof(b));
  CHECK(near(r.limit[0], 98) && near(r.limit[1], 100));
}

static bool is_default(const lnd_alarm_config_t *c)
{
  return c->enabled && c->on[0] && c->on[1] && near(c->limit[0], 100) && near(c->limit[1], 105);
}

static void damaged_settings_give_the_defaults(void)
{
  lnd_alarm_config_t c = {0}, r = {0};
  lnd_alarm_blob_t good = {0}, b;
  lnd_alarm_config_default(&c, TWO, 2);
  c.enabled = false;
  lnd_alarm_config_pack(&c, TWO, 2, &good);

  lnd_alarm_config_unpack(&r, TWO, 2, &good, 0);
  CHECK(is_default(&r));
  b = good;
  b.version = 99;
  lnd_alarm_config_unpack(&r, TWO, 2, &b, sizeof(b));
  CHECK(is_default(&r));
  b = good;
  b.count = 200;
  lnd_alarm_config_unpack(&r, TWO, 2, &b, sizeof(b));
  CHECK(is_default(&r));
  b = good;
  b.e[0].limit = NAN;
  b.e[1].limit = 9999;
  lnd_alarm_config_unpack(&r, TWO, 2, &b, sizeof(b));
  CHECK(near(r.limit[0], 100) && near(r.limit[1], 105));
}

#define RUN(t) do { s_n = 0; s_line_failed = 0; t(); printf("%s %s\n", s_line_failed ? "FAIL" : "ok  ", #t); s_failed += s_line_failed; } while (0)

int main(void)
{
  RUN(high_limit_is_exclusive);
  RUN(high_alarm_lasts_until_below_the_hysteresis);
  RUN(low_alarm_lasts_until_above_the_hysteresis);
  RUN(condition_not_met_is_silent);
  RUN(condition_without_data_is_silent);
  RUN(lost_signal_ends_the_alarm);
  RUN(nan_value_is_no_data);
  RUN(several_alarms_take_turns);
  RUN(defaults_match_the_design);
  RUN(the_driver_switches_one_alarm_off);
  RUN(the_driver_switches_all_alarms_off);
  RUN(the_limit_of_the_driver_replaces_the_built_in_one);
  RUN(a_step_moves_the_limit_and_stops_at_the_ends);
  RUN(many_small_steps_do_not_drift);
  RUN(stored_settings_come_back);
  RUN(stored_settings_follow_the_signal_not_the_index);
  RUN(damaged_settings_give_the_defaults);
  printf("%d failed\n", s_failed);
  return s_failed != 0;
}

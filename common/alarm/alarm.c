#include "alarm.h"

#include <math.h>
#include <string.h>

const lnd_alarm_rule_t lnd_alarm_defaults[] = {
    // signal, low, high, hysteresis, condition
    {"oil_press", 100, NAN, 10, "rpm", 2000, 10, 20, 500},  // 1 bar; an idling engine may have less
    {"coolant", NAN, 105, 2, NULL, 0, 1, 70, 130},
    {"oil_temp", NAN, 130, 2, NULL, 0, 1, 80, 160},
    {"afr", NAN, 14.7f, 0.2f, "map", 150, 0.1f, 11, 18},  // lean under boost
    {"vbat", 12, NAN, 0.2f, NULL, 0, 0.1f, 9, 14},
};
const int lnd_alarm_default_count = sizeof(lnd_alarm_defaults) / sizeof(lnd_alarm_defaults[0]);

static bool has_data(lnd_alarm_get_t get, const char *signal, float *v)
{
  return get(signal, v) && !isnan(*v);
}

void lnd_alarm_update(lnd_alarm_state_t *st, const lnd_alarm_rule_t *rules, const lnd_alarm_config_t *cfg, int count,
                      lnd_alarm_get_t get)
{
  for (int i = 0; i < count && i < LND_ALARM_MAX_RULES; i++)
  {
    const lnd_alarm_rule_t *r = &rules[i];
    float v, c;
    if (!cfg->enabled || !cfg->on[i] || !has_data(get, r->signal, &v) ||
        (r->cond_signal != NULL && (!has_data(get, r->cond_signal, &c) || c <= r->cond_min)))
    {
      st->active[i] = false;
      continue;
    }
    // An active alarm has to come back by the hysteresis.
    const float h = st->active[i] ? r->hysteresis : 0;
    st->active[i] = isnan(r->low) ? v > cfg->limit[i] - h : v < cfg->limit[i] + h;
  }
}

int lnd_alarm_shown(const lnd_alarm_state_t *st, int count, uint32_t now_ms)
{
  int n = 0;
  for (int i = 0; i < count && i < LND_ALARM_MAX_RULES; i++)
  {
    n += st->active[i];
  }
  if (n == 0)
  {
    return -1;
  }
  int turn = (int)(now_ms / LND_ALARM_ROTATE_MS % (uint32_t)n);
  for (int i = 0;; i++)
  {
    if (st->active[i] && turn-- == 0)
    {
      return i;
    }
  }
}

void lnd_alarm_config_default(lnd_alarm_config_t *cfg, const lnd_alarm_rule_t *rules, int count)
{
  memset(cfg, 0, sizeof(*cfg));
  cfg->enabled = true;
  for (int i = 0; i < count && i < LND_ALARM_MAX_RULES; i++)
  {
    cfg->on[i] = true;
    cfg->limit[i] = isnan(rules[i].low) ? rules[i].high : rules[i].low;
  }
}

void lnd_alarm_config_step(lnd_alarm_config_t *cfg, const lnd_alarm_rule_t *rules, int index, int dir)
{
  const lnd_alarm_rule_t *r = &rules[index];
  // to the nearest whole step, so that the error of 0.1 does not add up
  const float v = (roundf(cfg->limit[index] / r->step) + (float)dir) * r->step;
  cfg->limit[index] = fminf(fmaxf(v, r->min), r->max);
}

void lnd_alarm_config_pack(const lnd_alarm_config_t *cfg, const lnd_alarm_rule_t *rules, int count, lnd_alarm_blob_t *out)
{
  memset(out, 0, sizeof(*out));
  out->version = LND_ALARM_BLOB_VERSION;
  out->enabled = cfg->enabled;
  for (int i = 0; i < count && i < LND_ALARM_MAX_RULES; i++)
  {
    strncpy(out->e[i].signal, rules[i].signal, sizeof(out->e[i].signal) - 1);
    out->e[i].limit = cfg->limit[i];
    out->e[i].on = cfg->on[i];
    out->count++;
  }
}

void lnd_alarm_config_unpack(lnd_alarm_config_t *cfg, const lnd_alarm_rule_t *rules, int count, const lnd_alarm_blob_t *in,
                             size_t size)
{
  lnd_alarm_config_default(cfg, rules, count);
  if (size != sizeof(*in) || in->version != LND_ALARM_BLOB_VERSION || in->count > LND_ALARM_MAX_RULES)
  {
    return;
  }
  cfg->enabled = in->enabled != 0;
  for (int k = 0; k < in->count; k++)
  {
    for (int i = 0; i < count && i < LND_ALARM_MAX_RULES; i++)
    {
      if (strncmp(in->e[k].signal, rules[i].signal, sizeof(in->e[k].signal)) != 0)
      {
        continue;
      }
      cfg->on[i] = in->e[k].on != 0;
      const float v = in->e[k].limit;
      if (v >= rules[i].min && v <= rules[i].max)  // false for NAN
      {
        cfg->limit[i] = v;
      }
    }
  }
}

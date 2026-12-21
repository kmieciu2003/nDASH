#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// The driver's alarms: which signals are out of their limits right now. Plain C without
// ESP-IDF, tested on a PC (tests/host). The look is tasks/ui/alarm_view.c.
//
// An alarm lasts until the value is back in the limits by more than the hysteresis; there is no way to
// acknowledge it. No data (of the signal or of its condition) means no alarm.

#define LND_ALARM_MAX_RULES 16
#define LND_ALARM_ROTATE_MS 1000  // several alarms are shown in turn, this long each

typedef struct {
  const char *signal;
  float low, high;   // alarm below low / above high; NAN - no such limit
  float hysteresis;  // in the units of the signal
  const char *cond_signal;  // the alarm only works while this signal is above cond_min; NULL - always
  float cond_min;
  float step, min, max;  // how the driver may change the limit
} lnd_alarm_rule_t;

// What the driver has set, by the index of the rule.
typedef struct {
  bool enabled;  // all the alarms together
  bool on[LND_ALARM_MAX_RULES];
  float limit[LND_ALARM_MAX_RULES];  // replaces low or high, whichever the rule has
} lnd_alarm_config_t;

// The stored form. By the name of the signal, so that a new firmware with other rules keeps the rest.
#define LND_ALARM_BLOB_VERSION 1
typedef struct {
  uint8_t version, enabled, count, reserved;
  struct {
    char signal[16];
    float limit;
    uint8_t on, reserved[3];
  } e[LND_ALARM_MAX_RULES];
} lnd_alarm_blob_t;

typedef struct {
  bool active[LND_ALARM_MAX_RULES];
} lnd_alarm_state_t;

// The value of a signal by name; false - no data.
typedef bool (*lnd_alarm_get_t)(const char *signal, float *out);

// The built-in alarms (base units of the signals: kPa, °C, V, AFR).
extern const lnd_alarm_rule_t lnd_alarm_defaults[];
extern const int lnd_alarm_default_count;

void lnd_alarm_update(lnd_alarm_state_t *st, const lnd_alarm_rule_t *rules, const lnd_alarm_config_t *cfg, int count,
                      lnd_alarm_get_t get);

void lnd_alarm_config_default(lnd_alarm_config_t *cfg, const lnd_alarm_rule_t *rules, int count);

// Moves the limit of a rule by one step up (dir 1) or down (-1), within min..max.
void lnd_alarm_config_step(lnd_alarm_config_t *cfg, const lnd_alarm_rule_t *rules, int index, int dir);

void lnd_alarm_config_pack(const lnd_alarm_config_t *cfg, const lnd_alarm_rule_t *rules, int count, lnd_alarm_blob_t *out);

// What is missing or not usable takes the default.
void lnd_alarm_config_unpack(lnd_alarm_config_t *cfg, const lnd_alarm_rule_t *rules, int count, const lnd_alarm_blob_t *in,
                             size_t size);

// The index of the alarm to show at this moment, -1 when there is none.
int lnd_alarm_shown(const lnd_alarm_state_t *st, int count, uint32_t now_ms);

#ifdef __cplusplus
} /*extern "C"*/
#endif

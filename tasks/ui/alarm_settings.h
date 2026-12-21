#pragma once

#include "alarm.h"
#include "layout.h"

#ifdef __cplusplus
extern "C" {
#endif

// The alarm settings and their page over the whole screen: all alarms on/off, every alarm on/off and its
// limit. The header also has the switches of the SD card log (log_view.h) and of the demo (can.demo). Stored in NVS (LND_ALARM_NVS_KEY). Only the UI task may call these, with the LVGL lock held.
void lnd_alarm_settings_init(void);  // loads what is stored
const lnd_alarm_config_t *lnd_alarm_settings_get(void);

void lnd_alarm_settings_open(const lnd_layout_t *layout);
bool lnd_alarm_settings_is_open(void);
void lnd_alarm_settings_tap(const lnd_layout_t *layout, int x, int y);
void lnd_alarm_settings_update(void);  // every tick: stores the changes, closes a forgotten page

#ifdef __cplusplus
} /*extern "C"*/
#endif

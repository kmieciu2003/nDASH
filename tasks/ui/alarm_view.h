#pragma once

#include "layout.h"

#ifdef __cplusplus
extern "C" {
#endif

// The driver's alarms on top of every screen: the whole screen flashes red and a bar at the bottom shows
// the name and the value (common/alarm decides what is an alarm). LVGL lock held for both calls.
void lnd_alarm_view_init(void);
// Every tick of the UI task. page_open: a settings page covers the screen, nothing flashes over it.
void lnd_alarm_view_update(const lnd_layout_t *layout, bool page_open);

// A signal as the layout and the unit settings show it.
const char *lnd_alarm_title(const lnd_layout_t *layout, const char *signal);
void lnd_alarm_value_text(const lnd_layout_t *layout, const char *signal, float v, char *txt, size_t size);

#ifdef __cplusplus
} /*extern "C"*/
#endif

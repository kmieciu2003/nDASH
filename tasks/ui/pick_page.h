#pragma once

#include "layout.h"

#ifdef __cplusplus
extern "C" {
#endif

// The list of all the signals, opened by a tap on a tile with "pick" (common/pick). What is picked is stored in
// NVS (LND_PICK_NVS_KEY). Only the UI task may call these, with the LVGL lock held (init does not need it).
void lnd_pick_page_init(void);
const char *lnd_pick_page_signal(const lnd_layout_t *layout, int slot, const char *fallback);

void lnd_pick_page_open(const lnd_layout_t *layout, int slot);
bool lnd_pick_page_is_open(void);
bool lnd_pick_page_tap(const lnd_layout_t *layout, int x, int y);  // true: a signal was picked, build the screen again
void lnd_pick_page_update(void);                                   // every tick: closes a forgotten page

#ifdef __cplusplus
} /*extern "C"*/
#endif

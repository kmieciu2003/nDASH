#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// The SD card log on the screen: messages when a recording starts or fails, and the switch of the settings page.
void lnd_log_view_update(void);  // every few hundred ms

// The text and the colour of the switch: off / no card / recording.
const char *lnd_log_view_text(uint32_t *color);
void lnd_log_view_toggle(void);

#ifdef __cplusplus
} /*extern "C"*/
#endif

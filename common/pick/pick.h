#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Tiles whose signal the driver picks on the screen (tile field "pick": the slot, 1..LND_PICK_SLOTS): what is
// picked, its stored form and the geometry of the list. Plain C without ESP-IDF, tested on a PC (tests/host).

#define LND_PICK_SLOTS 6
#define LND_PICK_NAME_LEN 16
#define LND_PICK_VERSION 1

typedef struct {
  uint8_t version, reserved[3];
  char signal[LND_PICK_SLOTS][LND_PICK_NAME_LEN];  // empty - the signal of the layout
} lnd_pick_config_t;

// Takes the stored settings; what is not usable gives the signals of the layout.
void lnd_pick_load(lnd_pick_config_t *cfg, const void *stored, size_t size);
void lnd_pick_set(lnd_pick_config_t *cfg, int slot, const char *signal);

// The signal of a slot; fallback (the layout's) when nothing is picked or the picked one does not exist.
const char *lnd_pick_get(const lnd_pick_config_t *cfg, int slot, const char *fallback, bool (*exists)(const char *signal));

// The list: a header (next page, cancel) and a grid of signals.
#define LND_PICK_HEADER_H 84
#define LND_PICK_COLS 4
#define LND_PICK_ROWS 5
#define LND_PICK_PER_PAGE (LND_PICK_COLS * LND_PICK_ROWS)
#define LND_PICK_CELL_W 200
#define LND_PICK_CELL_H 79
#define LND_PICK_NEXT_X 400
#define LND_PICK_CANCEL_X 600

enum { LND_PICK_NONE = -1, LND_PICK_NEXT = -2, LND_PICK_CANCEL = -3 };

int lnd_pick_pages(int count);
// What a tap hits: the index of a signal (0..count-1) or LND_PICK_*.
int lnd_pick_hit(int x, int y, int page, int count);

#ifdef __cplusplus
} /*extern "C"*/
#endif

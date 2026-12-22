#pragma once
#include "kwp.h"
#include "tp20.h"

// The Golf Mk5 R32 (2008, PQ35) read over the OBD socket: two TP 2.0 channels, the engine
// (module 0x01) and the instrument cluster (0x07, it has the oil temperature sensor G266),
// each opened with the KWP session 10 89 and then asked for measuring blocks (21 gg).
// The field map was checked in this car with pican (~/claude/pican, README "Używane pola").
// Nothing else is ever sent: no other module (the ABS session turns ABS/ESP off), no
// clearing or reading of the fault memory.
//
// No RTOS: the owner feeds the received frames (r32_rx), sends what r32_poll gives back
// (calling it until it returns false) and gets the values through the callback.

typedef void (*r32_value_fn)(void *ctx, const char *signal, float value);

enum { R32_ENGINE, R32_CLUSTER, R32_CHANNELS };

typedef struct {
  tp20_t tp;
  bool active;           // opened and not yet failed or closed
  bool session;          // 10 89 accepted
  uint8_t service;       // of the request in flight (0 - none)
  uint8_t group;
  uint32_t next_at;      // no request before this (busy, the pace of the cluster)
  uint32_t retry_at;     // a closed channel opens again at this time
  uint8_t busy;
  uint32_t cycle;        // engine: the round of groups
  uint8_t step;
  uint32_t reads;        // groups read
  const char *error;     // the last error, for the log
  uint32_t errors;
} r32_chan_t;

typedef struct {
  r32_chan_t ch[R32_CHANNELS];
  r32_value_fn cb;
  void *ctx;
} r32_t;

void r32_init(r32_t *r, r32_value_fn cb, void *ctx);
void r32_rx(r32_t *r, const tp20_frame_t *f, uint32_t now);
bool r32_poll(r32_t *r, uint32_t now, tp20_frame_t *out);

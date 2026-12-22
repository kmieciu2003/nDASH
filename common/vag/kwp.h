#pragma once
#include <stdbool.h>
#include <stdint.h>

// KWP2000 of VAG: the measuring blocks ("Meas. Blocks - 08" in VCDS). The answer to
// 21 <group> is 61 <group> and up to 4 triples [formula, a, b]; kwp_decode turns a
// triple into a value by the known VAG formulas (pican/ui/vag/kwp.py).

typedef struct {
  uint8_t f, a, b;
  bool ok;  // a known formula: v holds the value
  float v;
} kwp_field_t;

typedef enum {
  KWP_OK,      // the positive answer to the service
  KWP_WAIT,    // 7F s 78: the answer comes later
  KWP_BUSY,    // 7F s 21: busy, ask again
  KWP_REJECT,  // 7F s xx: refused (e.g. 7F 21 12 - no such group)
  KWP_BAD,     // anything else
} kwp_status_t;

bool kwp_decode(uint8_t formula, uint8_t a, uint8_t b, float *out);
int kwp_parse_group(const uint8_t *r, int len, uint8_t group, kwp_field_t *out, int max);
kwp_status_t kwp_classify(const uint8_t *r, int len, uint8_t service);

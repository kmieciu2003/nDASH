#include "kwp.h"

#include <stdlib.h>

bool kwp_decode(uint8_t formula, uint8_t f_a, uint8_t f_b, float *out)
{
  const float a = f_a, b = f_b;
  float v;
  switch (formula)
  {
  case 0x01: v = 0.2f * a * b; break;               // /min
  case 0x02: v = a * 0.002f * b; break;             // %
  case 0x03: v = 0.002f * a * b; break;             // deg
  case 0x04: v = abs(f_b - 127) * 0.01f * a; break; // deg
  case 0x05: v = a * (b - 100) * 0.1f; break;       // °C
  case 0x06: v = 0.001f * a * b; break;             // V
  case 0x07: v = 0.01f * a * b; break;              // km/h
  case 0x08: v = 0.1f * a * b; break;
  case 0x09: v = (b - 127) * 0.02f * a; break;      // deg
  case 0x0F: v = 0.01f * a * b; break;              // ms
  case 0x10: v = f_b & f_a; break;                  // switch bits, a = mask
  case 0x12: v = 0.04f * a * b; break;              // mbar
  case 0x14: v = a * (b - 128) / 128; break;        // %
  case 0x15: v = 0.001f * a * b; break;             // V
  case 0x16: v = 0.001f * a * b; break;             // ms
  case 0x17: v = b / 256 * a; break;                // %
  case 0x1A: v = b - a; break;                      // °C
  case 0x21: v = f_a ? 100 * b / a : 0; break;      // %
  case 0x22: v = (b - 128) * 0.01f * a; break;      // kW
  case 0x23: v = 0.01f * a * b; break;              // l/h
  case 0x31: v = (b / 4) * a * 0.1f; break;         // mg/h
  case 0x36: v = a * 256 + b; break;
  case 0x37: v = a * b / 200; break;                // s
  default: return false;                            // unknown, or 0x11 (two ASCII characters)
  }
  *out = v;
  return true;
}

int kwp_parse_group(const uint8_t *r, int len, uint8_t group, kwp_field_t *out, int max)
{
  if (len < 2 || r[0] != 0x61 || r[1] != group)
  {
    return -1;
  }
  int n = 0;
  for (int i = 2; i + 2 < len && n < max; i += 3, n++)
  {
    kwp_field_t *f = &out[n];
    f->f = r[i];
    f->a = r[i + 1];
    f->b = r[i + 2];
    f->v = 0;
    f->ok = kwp_decode(f->f, f->a, f->b, &f->v);
  }
  return n;
}

kwp_status_t kwp_classify(const uint8_t *r, int len, uint8_t service)
{
  if (len >= 1 && r[0] == (uint8_t)(service + 0x40))
  {
    return KWP_OK;
  }
  if (len >= 3 && r[0] == 0x7F && r[1] == service)
  {
    return r[2] == 0x78 ? KWP_WAIT : r[2] == 0x21 ? KWP_BUSY : KWP_REJECT;
  }
  return KWP_BAD;
}

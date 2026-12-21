#include "tint.h"

#if __has_include(<esp_attr.h>)
#include <esp_attr.h>
#else
#define IRAM_ATTR  // a PC, tests/host
#endif

void IRAM_ATTR lnd_tint_copy(void *dst, const void *src, size_t n, uint32_t mask)
{
  uint32_t *d = dst;
  const uint32_t *s = src;
  for (size_t i = n / 32; i != 0; i--, d += 8, s += 8)
  {
    d[0] = s[0] | mask;
    d[1] = s[1] | mask;
    d[2] = s[2] | mask;
    d[3] = s[3] | mask;
    d[4] = s[4] | mask;
    d[5] = s[5] | mask;
    d[6] = s[6] | mask;
    d[7] = s[7] | mask;
  }
}

// Host tests of common/board/tint: tests/host/run.sh
#include "tint.h"

#include <stdio.h>
#include <string.h>

int main(void)
{
  int failed = 0;
  uint16_t src[16 * 3], dst[16 * 3 + 2];
  for (int i = 0; i < 48; i++) src[i] = (uint16_t)(i * 1367);
  src[0] = 0x0000;
  src[1] = 0xFFFF;
  src[2] = 0x07FF;
  memset(dst, 0xAA, sizeof(dst));
  lnd_tint_copy(dst, src, sizeof(src), 0xF800F800u);
  int bad = 0;
  for (int i = 0; i < 48; i++) bad += dst[i] != (uint16_t)(src[i] | 0xF800);
  printf("%s every_pixel_gets_the_red_of_the_mask\n", bad ? "FAIL" : "ok  ");
  failed += bad != 0;
  bad = dst[0] != 0xF800 || dst[1] != 0xFFFF;
  printf("%s black_turns_red_and_white_stays_white\n", bad ? "FAIL" : "ok  ");
  failed += bad;
  bad = dst[48] != 0xAAAA || dst[49] != 0xAAAA;
  printf("%s nothing_is_written_past_the_end\n", bad ? "FAIL" : "ok  ");
  failed += bad;
  printf("%d failed\n", failed);
  return failed != 0;
}

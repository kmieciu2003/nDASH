#include "pick.h"

#include <string.h>

void lnd_pick_load(lnd_pick_config_t *cfg, const void *stored, size_t size)
{
  memset(cfg, 0, sizeof(*cfg));
  if (stored != NULL && size == sizeof(*cfg) && ((const lnd_pick_config_t *)stored)->version == LND_PICK_VERSION)
  {
    memcpy(cfg, stored, sizeof(*cfg));
    for (int i = 0; i < LND_PICK_SLOTS; i++)
    {
      cfg->signal[i][LND_PICK_NAME_LEN - 1] = '\0';
    }
  }
  cfg->version = LND_PICK_VERSION;
}

static bool slot_ok(int slot)
{
  return slot >= 1 && slot <= LND_PICK_SLOTS;
}

void lnd_pick_set(lnd_pick_config_t *cfg, int slot, const char *signal)
{
  if (slot_ok(slot))
  {
    char *d = cfg->signal[slot - 1];
    memset(d, 0, LND_PICK_NAME_LEN);
    memcpy(d, signal, strnlen(signal, LND_PICK_NAME_LEN - 1));
  }
}

const char *lnd_pick_get(const lnd_pick_config_t *cfg, int slot, const char *fallback, bool (*exists)(const char *signal))
{
  if (!slot_ok(slot))
  {
    return fallback;
  }
  const char *s = cfg->signal[slot - 1];
  return s[0] != '\0' && exists(s) ? s : fallback;
}

int lnd_pick_pages(int count)
{
  return (count + LND_PICK_PER_PAGE - 1) / LND_PICK_PER_PAGE;
}

int lnd_pick_hit(int x, int y, int page, int count)
{
  if (x < 0 || y < 0)
  {
    return LND_PICK_NONE;
  }
  if (y < LND_PICK_HEADER_H)
  {
    if (x >= LND_PICK_CANCEL_X)
    {
      return LND_PICK_CANCEL;
    }
    return x >= LND_PICK_NEXT_X && lnd_pick_pages(count) > 1 ? LND_PICK_NEXT : LND_PICK_NONE;
  }
  const int col = x / LND_PICK_CELL_W, row = (y - LND_PICK_HEADER_H) / LND_PICK_CELL_H;
  const int i = page * LND_PICK_PER_PAGE + row * LND_PICK_COLS + col;
  return col < LND_PICK_COLS && row < LND_PICK_ROWS && i < count ? i : LND_PICK_NONE;
}

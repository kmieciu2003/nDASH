#include "alarm_view.h"
#include "alarm.h"
#include "alarm_settings.h"
#include "board.h"
#include "lvgl.h"
#include "settings.h"
#include "signals.h"
#include "units.h"

#include <esp_log.h>
#include <esp_timer.h>
#include <stdio.h>
#include <string.h>

static const char *TAG = "alarm";

#define FLASH_HALF_PERIOD_MS 200  // 2.5 Hz
#define TEXT_PERIOD_MS 200        // the value in the bar is redrawn at most this often
#define BAR_H 72
#define COLOR_FLASH 0xFF0000
#define COLOR_BAR   0xC00000

static lv_obj_t *s_flash, *s_bar, *s_text;
static lnd_alarm_state_t s_state;

static lv_obj_t *panel(int y, int h, uint32_t color, lv_opa_t opa)
{
  lv_obj_t *o = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(o);
  lv_obj_set_pos(o, 0, y);
  lv_obj_set_size(o, LND_LCD_WIDTH, h);
  lv_obj_set_clickable(o, false);
  lv_obj_set_scrollable(o, false);
  lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
  lv_obj_set_style_bg_opa(o, opa, 0);
  lv_obj_set_hidden(o, true);
  return o;
}

void lnd_alarm_view_init(void)
{
  s_flash = panel(0, (int)LND_LCD_HEIGHT - BAR_H, COLOR_FLASH, LV_OPA_60);  // the numbers stay readable through it
  s_bar = panel((int)LND_LCD_HEIGHT - BAR_H, BAR_H, COLOR_BAR, LV_OPA_COVER);
  s_text = lv_label_create(s_bar);
  lv_obj_set_style_text_font(s_text, &lv_font_montserrat_48, 0);
  lv_obj_set_style_text_color(s_text, lv_color_white(), 0);
  lv_obj_center(s_text);
}

static bool signal_value(const char *name, float *out)
{
  return lnd_signal_get(lnd_signal_find(name), out);
}

static const lnd_signal_def_t *signal_def(const lnd_layout_t *layout, const char *signal)
{
  for (int i = 0; i < layout->signal_count; i++)
  {
    if (strcmp(layout->signals[i].name, signal) == 0)
    {
      return &layout->signals[i];
    }
  }
  return NULL;
}

const char *lnd_alarm_title(const lnd_layout_t *layout, const char *signal)
{
  const lnd_signal_def_t *d = signal_def(layout, signal);
  return d != NULL && d->title[0] != '\0' ? d->title : signal;
}

void lnd_alarm_value_text(const lnd_layout_t *layout, const char *signal, float v, char *txt, size_t size)
{
  const lnd_signal_def_t *d = signal_def(layout, signal);
  lnd_shown_t shown = {.value = v, .unit = d != NULL ? d->unit : "", .decimals = d != NULL ? d->decimals : 1};
  if (d != NULL)
  {
    lnd_display_settings_t u;
    lnd_settings_get_display(&u);
    lnd_units_convert(d->units, &u, v, d->decimals, &shown);  // leaves it alone when nothing applies
  }
  snprintf(txt, size, "%.*f %s", shown.decimals, (double)shown.value, shown.unit);
}

void lnd_alarm_view_update(const lnd_layout_t *layout)
{
  static int last = -1;
  static uint32_t since, text_ms;
  static bool flash;

  const uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
  lnd_alarm_update(&s_state, lnd_alarm_defaults, lnd_alarm_settings_get(), lnd_alarm_default_count, signal_value);
  // The settings are on top of the screen: nothing flashes there, the alarm goes on when they are closed.
  const int shown = lnd_alarm_settings_is_open() ? -1 : lnd_alarm_shown(&s_state, lnd_alarm_default_count, now);

  if ((shown >= 0) != (last >= 0))
  {
    since = now;
    lv_obj_set_hidden(s_bar, shown < 0);
    ESP_LOGW(TAG, "%s", shown < 0 ? "over" : lnd_alarm_defaults[shown].signal);
  }
  if (shown >= 0 && (shown != last || now - text_ms >= TEXT_PERIOD_MS))
  {
    text_ms = now;
    const char *signal = lnd_alarm_defaults[shown].signal;
    float v = 0;
    signal_value(signal, &v);
    char value[24], txt[64];
    lnd_alarm_value_text(layout, signal, v, value, sizeof(value));
    snprintf(txt, sizeof(txt), LV_SYMBOL_WARNING " %s  %s", lnd_alarm_title(layout, signal), value);
    if (strcmp(txt, lv_label_get_text(s_text)) != 0)
    {
      lv_label_set_text(s_text, txt);
    }
  }
  last = shown;

  const bool on = shown >= 0 && (now - since) / FLASH_HALF_PERIOD_MS % 2 == 0;
  if (on != flash)
  {
    flash = on;
    lv_obj_set_hidden(s_flash, !on);
  }
}

#include "alarm_settings.h"
#include "alarm_view.h"
#include "board.h"
#include "conf.h"
#include "log_view.h"
#include "lvgl.h"
#include "settings.h"

#include <esp_log.h>
#include <esp_timer.h>
#include <math.h>
#include <nvs.h>
#include <stdio.h>
#include <string.h>

static const char *TAG = "alarm_set";

#define CLOSE_AFTER_MS 30000  // without a touch: an alarm does not flash while the page is open
#define SAVE_DELAY_MS 2000    // after the last change, not on every tap

// The page: a header and one row per alarm. The buttons are big enough for a finger on the 4.3" screen.
#define HEADER_H 84
#define ROW_H 78
#define ROWS_MAX 5
#define BTN_H 70
#define HEADER_W 190  // the four buttons of the header
#define MASTER_X 8
#define LOG_X 206
#define DEMO_X 404
#define CLOSE_X 602
#define ONOFF_X 232
#define ONOFF_W 110
#define MINUS_X 354
#define PLUS_X 682
#define STEP_W 110

#define COLOR_BG 0x0B1015
#define COLOR_ON 0x1E8E3E
#define COLOR_OFF 0x5A5A5A
#define COLOR_BTN 0x2A3A48
#define COLOR_DIM 0x707070
#define COLOR_DEMO 0xB07000  // made-up values are on the screen

static lnd_alarm_config_t s_cfg;
static lv_obj_t *s_page;
static lv_obj_t *s_log, *s_demo;
static lv_obj_t *s_master, *s_onoff[ROWS_MAX], *s_value[ROWS_MAX];
static int64_t s_touch_ms, s_change_ms;
static bool s_dirty;

static int64_t now_ms(void)
{
  return esp_timer_get_time() / 1000;
}

static int rows(void)
{
  return lnd_alarm_default_count < ROWS_MAX ? lnd_alarm_default_count : ROWS_MAX;
}

void lnd_alarm_settings_init(void)
{
  lnd_alarm_blob_t blob = {0};
  size_t size = sizeof(blob);
  nvs_handle_t h;
  if (nvs_open(LND_CONFIG_NVS_NAMESPACE, NVS_READONLY, &h) != ESP_OK)
  {
    size = 0;
  }
  else
  {
    if (nvs_get_blob(h, LND_ALARM_NVS_KEY, &blob, &size) != ESP_OK)
    {
      size = 0;
    }
    nvs_close(h);
  }
  lnd_alarm_config_unpack(&s_cfg, lnd_alarm_defaults, lnd_alarm_default_count, &blob, size);
  ESP_LOGI(TAG, "alarms %s, settings %s", s_cfg.enabled ? "on" : "OFF", size != 0 ? "stored" : "built-in");
}

static void save(void)
{
  s_dirty = false;
  lnd_alarm_blob_t blob;
  lnd_alarm_config_pack(&s_cfg, lnd_alarm_defaults, lnd_alarm_default_count, &blob);
  nvs_handle_t h;
  esp_err_t err = nvs_open(LND_CONFIG_NVS_NAMESPACE, NVS_READWRITE, &h);
  if (err == ESP_OK)
  {
    err = nvs_set_blob(h, LND_ALARM_NVS_KEY, &blob, sizeof(blob));
    if (err == ESP_OK)
    {
      err = nvs_commit(h);
    }
    nvs_close(h);
  }
  if (err != ESP_OK)
  {
    ESP_LOGE(TAG, "not saved: %s", esp_err_to_name(err));
    return;
  }
  ESP_LOGI(TAG, "saved");
}

const lnd_alarm_config_t *lnd_alarm_settings_get(void)
{
  return &s_cfg;
}

static lv_obj_t *text(lv_obj_t *parent, const lv_font_t *font, const char *txt)
{
  lv_obj_t *l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, lv_color_white(), 0);
  lv_label_set_text(l, txt);
  return l;
}

static lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color)
{
  lv_obj_t *o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  lv_obj_set_scrollable(o, false);
  lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  return o;
}

static lv_obj_t *button(int x, int y, int w, uint32_t color, const lv_font_t *font, const char *txt)
{
  lv_obj_t *b = box(s_page, x, y, w, BTN_H, color);
  lv_obj_set_style_radius(b, 10, 0);
  lv_obj_center(text(b, font, txt));
  return b;
}

static void show_switch(lv_obj_t *b, bool on, const char *on_txt, const char *off_txt)
{
  lv_obj_set_style_bg_color(b, lv_color_hex(on ? COLOR_ON : COLOR_OFF), 0);
  lv_label_set_text(lv_obj_get_child(b, 0), on ? on_txt : off_txt);
}

static void show_log(void)
{
  uint32_t color;
  const char *txt = lnd_log_view_text(&color);
  lv_obj_t *l = lv_obj_get_child(s_log, 0);
  if (strcmp(lv_label_get_text(l), txt) != 0)
  {
    lv_label_set_text(l, txt);
    lv_obj_set_style_bg_color(s_log, lv_color_hex(color), 0);
  }
}

static void show_demo(void)
{
  lnd_can_settings_t can;
  lnd_settings_get_can(&can);
  lv_obj_set_style_bg_color(s_demo, lv_color_hex(can.demo ? COLOR_DEMO : COLOR_OFF), 0);
  lv_label_set_text(lv_obj_get_child(s_demo, 0), can.demo ? "DEMO ON" : "DEMO OFF");
}

// can_task follows the settings: it starts or stops the generator at once.
static void toggle_demo(void)
{
  lnd_can_settings_t can;
  lnd_settings_get_can(&can);
  can.demo = !can.demo;
  const esp_err_t err = lnd_settings_set_can(&can);
  if (err != ESP_OK)
  {
    ESP_LOGE(TAG, "demo not saved: %s", esp_err_to_name(err));
  }
  show_demo();
}

static void refresh(const lnd_layout_t *layout)
{
  show_switch(s_master, s_cfg.enabled, "ALARM ON", "ALARM OFF");
  for (int i = 0; i < rows(); i++)
  {
    const lnd_alarm_rule_t *r = &lnd_alarm_defaults[i];
    char value[24], txt[32];
    lnd_alarm_value_text(layout, r->signal, s_cfg.limit[i], value, sizeof(value));
    snprintf(txt, sizeof(txt), "%s %s", isnan(r->low) ? ">" : "<", value);
    lv_label_set_text(s_value[i], txt);
    const bool works = s_cfg.enabled && s_cfg.on[i];
    lv_obj_set_style_text_color(s_value[i], lv_color_hex(works ? 0xFFFFFF : COLOR_DIM), 0);
    show_switch(s_onoff[i], s_cfg.on[i], "ON", "OFF");
  }
}

void lnd_alarm_settings_open(const lnd_layout_t *layout)
{
  s_touch_ms = now_ms();
  s_page = box(lv_layer_top(), 0, 0, LND_LCD_WIDTH, LND_LCD_HEIGHT, COLOR_BG);
  s_master = button(MASTER_X, 8, HEADER_W, COLOR_ON, &lv_font_montserrat_26, "");
  s_log = button(LOG_X, 8, HEADER_W, COLOR_OFF, &lv_font_montserrat_26, "");
  show_log();
  s_demo = button(DEMO_X, 8, HEADER_W, COLOR_OFF, &lv_font_montserrat_26, "");
  show_demo();
  button(CLOSE_X, 8, HEADER_W, COLOR_BTN, &lv_font_montserrat_26, "DONE");
  for (int i = 0; i < rows(); i++)
  {
    const int y = HEADER_H + i * ROW_H;
    lv_obj_set_pos(text(s_page, &lv_font_montserrat_36, lnd_alarm_title(layout, lnd_alarm_defaults[i].signal)), 14, y + 16);
    s_onoff[i] = button(ONOFF_X, y, ONOFF_W, COLOR_ON, &lv_font_montserrat_36, "");
    button(MINUS_X, y, STEP_W, COLOR_BTN, &lv_font_montserrat_48, LV_SYMBOL_MINUS);
    button(PLUS_X, y, STEP_W, COLOR_BTN, &lv_font_montserrat_48, LV_SYMBOL_PLUS);
    s_value[i] = text(s_page, &lv_font_montserrat_36, "");
    lv_obj_set_pos(s_value[i], MINUS_X + STEP_W, y + 16);
    lv_obj_set_width(s_value[i], PLUS_X - MINUS_X - STEP_W);
    lv_obj_set_style_text_align(s_value[i], LV_TEXT_ALIGN_CENTER, 0);
  }
  refresh(layout);
}

bool lnd_alarm_settings_is_open(void)
{
  return s_page != NULL;
}

static void close_page(void)
{
  lv_obj_delete(s_page);
  s_page = NULL;
}

static bool in(int v, int from, int size)
{
  return v >= from && v < from + size;
}

void lnd_alarm_settings_tap(const lnd_layout_t *layout, int x, int y)
{
  s_touch_ms = now_ms();
  bool changed = false;
  const int row = y >= HEADER_H ? (y - HEADER_H) / ROW_H : -1;
  if (row < 0)
  {
    if (in(x, CLOSE_X, HEADER_W))
    {
      close_page();
      return;
    }
    if (in(x, DEMO_X, HEADER_W))
    {
      toggle_demo();
    }
    if (in(x, LOG_X, HEADER_W))
    {
      lnd_log_view_toggle();
    }
    if (in(x, MASTER_X, HEADER_W))
    {
      s_cfg.enabled = !s_cfg.enabled;
      changed = true;
    }
  }
  else if (row < rows())
  {
    if (in(x, ONOFF_X, ONOFF_W))
    {
      s_cfg.on[row] = !s_cfg.on[row];
      changed = true;
    }
    else if (in(x, MINUS_X, STEP_W) || in(x, PLUS_X, STEP_W))
    {
      lnd_alarm_config_step(&s_cfg, lnd_alarm_defaults, row, x >= PLUS_X ? 1 : -1);
      changed = true;
    }
  }
  if (changed)
  {
    s_dirty = true;
    s_change_ms = s_touch_ms;
    refresh(layout);
  }
}

void lnd_alarm_settings_update(void)
{
  const int64_t now = now_ms();
  if (s_page != NULL && now - s_touch_ms >= CLOSE_AFTER_MS)
  {
    close_page();
  }
  if (s_page != NULL)
  {
    show_log();  // the card can come and go while the page is open
  }
  if (s_dirty && (s_page == NULL || now - s_change_ms >= SAVE_DELAY_MS))
  {
    save();
  }
}

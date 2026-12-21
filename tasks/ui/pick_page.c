#include "pick_page.h"
#include "board.h"
#include "conf.h"
#include "lvgl.h"
#include "pick.h"

#include <esp_log.h>
#include <esp_timer.h>
#include <nvs.h>
#include <stdio.h>
#include <string.h>

static const char *TAG = "pick";

#define CLOSE_AFTER_MS 30000  // without a touch
#define GAP 6                 // between the buttons

#define COLOR_BG 0x0B1015
#define COLOR_BTN 0x2A3A48
#define COLOR_NOW 0x1E8E3E  // what the tile shows now

static lnd_pick_config_t s_cfg;
static lv_obj_t *s_page;
static int s_slot, s_page_no;
static int64_t s_touch_ms;
static const lnd_layout_t *s_layout;  // for exists(), set around a call

static bool exists(const char *signal)
{
  return lnd_layout_find_signal(s_layout, signal) != NULL;
}

void lnd_pick_page_init(void)
{
  lnd_pick_config_t stored;
  size_t size = sizeof(stored);
  nvs_handle_t h;
  esp_err_t err = nvs_open(LND_CONFIG_NVS_NAMESPACE, NVS_READONLY, &h);
  if (err == ESP_OK)
  {
    err = nvs_get_blob(h, LND_PICK_NVS_KEY, &stored, &size);
    nvs_close(h);
  }
  lnd_pick_load(&s_cfg, err == ESP_OK ? &stored : NULL, size);
}

static void save(void)
{
  nvs_handle_t h;
  esp_err_t err = nvs_open(LND_CONFIG_NVS_NAMESPACE, NVS_READWRITE, &h);
  if (err == ESP_OK)
  {
    err = nvs_set_blob(h, LND_PICK_NVS_KEY, &s_cfg, sizeof(s_cfg));
    if (err == ESP_OK)
    {
      err = nvs_commit(h);
    }
    nvs_close(h);
  }
  if (err != ESP_OK)
  {
    ESP_LOGE(TAG, "not saved: %s", esp_err_to_name(err));
  }
}

const char *lnd_pick_page_signal(const lnd_layout_t *layout, int slot, const char *fallback)
{
  s_layout = layout;
  return lnd_pick_get(&s_cfg, slot, fallback, exists);
}

// The signal of the layout for this slot, whatever is picked.
static const char *layout_signal(const lnd_layout_t *layout, int slot)
{
  for (int s = 0; s < layout->count; s++)
  {
    for (int i = 0; i < layout->screens[s].widget_count; i++)
    {
      const lnd_widget_t *w = &layout->screens[s].widgets[i];
      if (w->type == LND_WIDGET_TILE && w->tile.pick == slot)
      {
        return w->signal;
      }
    }
  }
  return "";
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

static lv_obj_t *text(lv_obj_t *parent, const lv_font_t *font, const char *txt)
{
  lv_obj_t *l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, lv_color_white(), 0);
  lv_label_set_text(l, txt);
  return l;
}

// The cell of the tap area with a gap around the visible button.
static void button(int x, int y, int w, int h, uint32_t color, const lv_font_t *font, const char *txt)
{
  lv_obj_t *b = box(s_page, x + GAP / 2, y + GAP / 2, w - GAP, h - GAP, color);
  lv_obj_set_style_radius(b, 10, 0);
  lv_obj_center(text(b, font, txt));
}

static void draw(const lnd_layout_t *layout)
{
  if (s_page != NULL)
  {
    lv_obj_delete(s_page);
  }
  s_page = box(lv_layer_top(), 0, 0, LND_LCD_WIDTH, LND_LCD_HEIGHT, COLOR_BG);
  char txt[32];
  snprintf(txt, sizeof(txt), "TILE %d", s_slot);
  lv_obj_set_pos(text(s_page, &lv_font_montserrat_48, txt), 14, 16);
  const int pages = lnd_pick_pages(layout->signal_count);
  if (pages > 1)
  {
    snprintf(txt, sizeof(txt), "%d/%d " LV_SYMBOL_RIGHT, s_page_no + 1, pages);
    button(LND_PICK_NEXT_X, 0, LND_PICK_CANCEL_X - LND_PICK_NEXT_X, LND_PICK_HEADER_H, COLOR_BTN, &lv_font_montserrat_36, txt);
  }
  button(LND_PICK_CANCEL_X, 0, (int)LND_LCD_WIDTH - LND_PICK_CANCEL_X, LND_PICK_HEADER_H, COLOR_BTN, &lv_font_montserrat_36, "CANCEL");

  const char *now = lnd_pick_page_signal(layout, s_slot, layout_signal(layout, s_slot));
  for (int k = 0; k < LND_PICK_PER_PAGE; k++)
  {
    const int i = s_page_no * LND_PICK_PER_PAGE + k;
    if (i >= layout->signal_count)
    {
      break;
    }
    const lnd_signal_def_t *d = &layout->signals[i];
    button(k % LND_PICK_COLS * LND_PICK_CELL_W, LND_PICK_HEADER_H + k / LND_PICK_COLS * LND_PICK_CELL_H, LND_PICK_CELL_W,
           LND_PICK_CELL_H, strcmp(d->name, now) == 0 ? COLOR_NOW : COLOR_BTN, &lv_font_montserrat_26,
           d->title[0] != '\0' ? d->title : d->name);
  }
}

void lnd_pick_page_open(const lnd_layout_t *layout, int slot)
{
  s_slot = slot;
  s_page_no = 0;
  s_touch_ms = esp_timer_get_time() / 1000;
  draw(layout);
}

bool lnd_pick_page_is_open(void)
{
  return s_page != NULL;
}

static void close_page(void)
{
  lv_obj_delete(s_page);
  s_page = NULL;
}

bool lnd_pick_page_tap(const lnd_layout_t *layout, int x, int y)
{
  s_touch_ms = esp_timer_get_time() / 1000;
  const int hit = lnd_pick_hit(x, y, s_page_no, layout->signal_count);
  if (hit == LND_PICK_CANCEL)
  {
    close_page();
  }
  else if (hit == LND_PICK_NEXT)
  {
    s_page_no = (s_page_no + 1) % lnd_pick_pages(layout->signal_count);
    draw(layout);
  }
  else if (hit >= 0)
  {
    lnd_pick_set(&s_cfg, s_slot, layout->signals[hit].name);
    ESP_LOGI(TAG, "tile %d: %s", s_slot, layout->signals[hit].name);
    save();
    close_page();
    return true;
  }
  return false;
}

void lnd_pick_page_update(void)
{
  if (s_page != NULL && esp_timer_get_time() / 1000 - s_touch_ms >= CLOSE_AFTER_MS)
  {
    close_page();
  }
}

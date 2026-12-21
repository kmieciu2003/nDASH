#include "log_view.h"
#include "logger_task.h"
#include "overlay.h"
#include "settings.h"

#include <esp_log.h>
#include <stdio.h>
#include <string.h>

static const char *TAG = "log_view";

static bool is_on(lnd_log_settings_t *cfg)
{
  lnd_settings_get_log(cfg);
  return cfg->mode != LND_LOG_MANUAL;
}

const char *lnd_log_view_text(uint32_t *color)
{
  lnd_log_settings_t cfg;
  lnd_log_status_t st;
  lnd_logger_get_status(&st);
  const bool on = is_on(&cfg);
  if (st.state == LND_LOG_RECORDING)
  {
    *color = 0x1E8E3E;
    return "LOG REC";
  }
  *color = on ? 0xB07000 : 0x5A5A5A;
  if (!on)
  {
    return "LOG OFF";
  }
  return st.state == LND_LOG_NO_CARD ? "NO SD" : (st.error == LND_LOG_ERR_FULL ? "SD FULL" : "LOG ON");
}

void lnd_log_view_toggle(void)
{
  lnd_log_settings_t cfg;
  lnd_log_status_t st;
  lnd_logger_get_status(&st);
  const bool turn_on = !is_on(&cfg) && st.state != LND_LOG_RECORDING;
  cfg.mode = turn_on ? LND_LOG_BOOT : LND_LOG_MANUAL;
  if (lnd_settings_set_log(&cfg) != ESP_OK)
  {
    ESP_LOGE(TAG, "not saved");
  }
  if (turn_on)
  {
    lnd_logger_request_start();
  }
  else
  {
    lnd_logger_request_stop();
  }
}

void lnd_log_view_update(void)
{
  static lnd_log_state_t last_state = LND_LOG_NO_CARD;
  static char last_file[sizeof(((lnd_log_status_t *)0)->file)];
  lnd_log_status_t st;
  lnd_logger_get_status(&st);
  if (st.state == last_state && strcmp(st.file, last_file) == 0)
  {
    return;
  }
  const bool was_recording = last_state == LND_LOG_RECORDING;
  last_state = st.state;
  strlcpy(last_file, st.file, sizeof(last_file));

  char txt[40];
  if (st.state == LND_LOG_RECORDING)
  {
    snprintf(txt, sizeof(txt), "SD log: %s", st.file);
    lnd_ui_toast(txt);
  }
  else if (was_recording)
  {
    lnd_ui_toast(st.error == LND_LOG_ERR_FULL ? "SD card full, log stopped"
                 : st.error != LND_LOG_ERR_NONE ? "SD card lost, log stopped"
                                                : "SD log stopped");
  }
}

#include "media.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "conf.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_spiffs.h"
#include "nvs.h"

static const char *TAG = "media";

static volatile uint32_t s_generation;
static volatile bool s_stock = true;

void lnd_media_mount(void)
{
  nvs_handle_t h;
  uint8_t changed = 0;
  if (nvs_open(LND_CONFIG_NVS_NAMESPACE, NVS_READONLY, &h) == ESP_OK)
  {
    nvs_get_u8(h, LND_MEDIA_CHANGED_NVS_KEY, &changed);
    nvs_close(h);
  }
  s_stock = changed == 0;
  esp_vfs_spiffs_conf_t fs = {
      .base_path = LND_MEDIA_BASE_PATH,
      .partition_label = LND_MEDIA_PARTITION,
      .max_files = 4,
      .format_if_mount_failed = true,  // it only holds pictures; an unformatted partition is just empty
  };
  esp_err_t err = esp_vfs_spiffs_register(&fs);
  if (err != ESP_OK)
  {
    ESP_LOGE(TAG, "Mount %s failed: %s", LND_MEDIA_PARTITION, esp_err_to_name(err));
  }
}

bool lnd_media_name_ok(const char *n)
{
  const size_t len = strlen(n);
  if (len == 0 || len > 31 || n[0] == '.')
  {
    return false;
  }
  for (; *n; n++)
  {
    const bool ok = (*n >= 'a' && *n <= 'z') || (*n >= 'A' && *n <= 'Z') || (*n >= '0' && *n <= '9') || *n == '.' ||
                    *n == '_' || *n == '-';
    if (!ok)
    {
      return false;
    }
  }
  return true;
}

void lnd_media_changed(void)
{
  s_generation++;
  if (!s_stock)
  {
    return;
  }
  s_stock = false;
  nvs_handle_t h;
  if (nvs_open(LND_CONFIG_NVS_NAMESPACE, NVS_READWRITE, &h) == ESP_OK)
  {
    if (nvs_set_u8(h, LND_MEDIA_CHANGED_NVS_KEY, 1) != ESP_OK || nvs_commit(h) != ESP_OK)
    {
      ESP_LOGE(TAG, "the change of the files is not remembered");
    }
    nvs_close(h);
  }
}

bool lnd_media_stock(void)
{
  return s_stock;
}

uint32_t lnd_media_generation(void)
{
  return s_generation;
}

void *lnd_media_read(const char *name, size_t *size)
{
  if (!lnd_media_name_ok(name))
  {
    return NULL;
  }
  char path[sizeof(LND_MEDIA_BASE_PATH) + 40];
  snprintf(path, sizeof(path), LND_MEDIA_BASE_PATH "/%s", name);
  // read(), not fread(): stdio would split the file into tiny reads, each a slow SPIFFS lookup
  const int fd = open(path, O_RDONLY);
  if (fd < 0)
  {
    return NULL;
  }
  struct stat st;
  const long len = fstat(fd, &st) == 0 ? (long)st.st_size : 0;
  void *buf = len > 0 ? heap_caps_malloc((size_t)len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) : NULL;
  if (buf != NULL && read(fd, buf, (size_t)len) != (ssize_t)len)
  {
    free(buf);
    buf = NULL;
  }
  close(fd);
  if (buf != NULL && size != NULL)
  {
    *size = (size_t)len;
  }
  return buf;
}

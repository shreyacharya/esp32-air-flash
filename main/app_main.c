/**
 * @file app_main.c
 * @brief esp32-air-flash entry point.
 */
#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_ota_ops.h"

static const char *TAG = "app";

void app_main(void)
{
    const esp_app_desc_t *app = esp_app_get_description();
    const esp_partition_t *running = esp_ota_get_running_partition();
    ESP_LOGI(TAG, "esp32-air-flash %s running from %s", app->version, running->label);
}

/**
 * @file app_main.c
 * @brief esp32-air-flash: join Wi-Fi, serve uploads, keep this image only if that works.
 */
#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "health.h"
#include "led.h"
#include "nvs_flash.h"
#include "ota_server.h"
#include "wifi.h"

#define WIFI_WAIT_MS 15000u

static const char *TAG = "app";

static void init_nvs(void)
{
    esp_err_t err = nvs_flash_init();   /* Wi-Fi keeps its calibration here */
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
}

void app_main(void)
{
    const esp_app_desc_t *app = esp_app_get_description();
    ESP_LOGI(TAG, "esp32-air-flash %s running from %s", app->version, esp_ota_get_running_partition()->label);
    health_start();
    led_start(app->version);
    init_nvs();
    while (!wifi_connect_blocking(WIFI_WAIT_MS)) {
        ESP_LOGW(TAG, "no Wi-Fi yet: check CONFIG_AIRFLASH_WIFI_SSID / PASSWORD");
    }
    ESP_ERROR_CHECK(ota_server_start());
    health_report_ok();
}

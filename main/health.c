/**
 * @file health.c
 * @brief A new image boots in PENDING_VERIFY. Only an image that can connect to Wi-Fi and
 *        serve uploads is kept: anything else would lock the board out of cable-free updates.
 */
#include "health.h"

#include "esp_log.h"
#include "esp_system.h"
#include "esp_ota_ops.h"
#include "esp_timer.h"

static const char *TAG = "health";
static esp_timer_handle_t rollback_timer;

static esp_ota_img_states_t running_state(void)
{
    esp_ota_img_states_t state = ESP_OTA_IMG_UNDEFINED;
    (void)esp_ota_get_state_partition(esp_ota_get_running_partition(), &state);
    return state;
}

static void on_rollback_timeout(void *arg)
{
    (void)arg;
    ESP_LOGE(TAG, "not healthy after %u ms: rolling back", (unsigned)HEALTH_TIMEOUT_MS);
    esp_err_t err = esp_ota_mark_app_invalid_rollback_and_reboot();
    /* Returns only when otadata knows no other valid slot, as on the first update after a
     * cable flash. A plain restart still rolls back: the bootloader marks this pending
     * image ABORTED and boots the old one. */
    ESP_LOGW(TAG, "rollback call returned %s: restarting", esp_err_to_name(err));
    esp_restart();
}

void health_start(void)
{
    if (running_state() != ESP_OTA_IMG_PENDING_VERIFY) {
        return;
    }
    const esp_timer_create_args_t args = { .callback = on_rollback_timeout, .name = "rollback" };
    ESP_ERROR_CHECK(esp_timer_create(&args, &rollback_timer));
    ESP_ERROR_CHECK(esp_timer_start_once(rollback_timer, (uint64_t)HEALTH_TIMEOUT_MS * 1000u));
    ESP_LOGW(TAG, "new image on trial: rollback in %u s unless healthy", (unsigned)(HEALTH_TIMEOUT_MS / 1000u));
}

void health_report_ok(void)
{
    if (running_state() != ESP_OTA_IMG_PENDING_VERIFY) {
        ESP_LOGI(TAG, "valid");
        return;
    }
#if CONFIG_AIRFLASH_SELF_TEST_FAIL
    ESP_LOGW(TAG, "self-test failure build: never marking valid");
#else
    esp_timer_stop(rollback_timer);
    esp_ota_mark_app_valid_cancel_rollback();
    ESP_LOGI(TAG, "valid");
#endif
}

const char *health_state_name(void)
{
    switch (running_state()) {
    case ESP_OTA_IMG_PENDING_VERIFY: return "pending";
    case ESP_OTA_IMG_VALID:          return "valid";
    case ESP_OTA_IMG_UNDEFINED:      return "valid";   /* flashed by cable: no trial */
    case ESP_OTA_IMG_NEW:            return "new";
    case ESP_OTA_IMG_INVALID:        return "invalid";
    case ESP_OTA_IMG_ABORTED:        return "aborted";
    default:                         return "unknown";
    }
}

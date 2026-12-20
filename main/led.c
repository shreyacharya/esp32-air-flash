/**
 * @file led.c
 * @brief One WS2812 on CONFIG_AIRFLASH_LED_GPIO, driven by the led_strip component.
 */
#include "led.h"

#include <stdlib.h>
#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led_strip.h"

#define LED_BRIGHTNESS 32u   /* of 255: bright enough, not blinding */

typedef struct { uint8_t r, g, b; } led_colour_t;

static const char *TAG = "led";
static const led_colour_t palette[] = {
    { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 1, 0 }, { 0, 1, 1 }, { 1, 0, 1 },
};
static const char *const palette_names[] = { "red", "green", "blue", "yellow", "cyan", "magenta" };
static led_strip_handle_t strip;
static led_colour_t colour;

/* "0.1.3" -> 3; anything unparsable -> 0 */
static unsigned patch_of(const char *version)
{
    const char *last_dot = strrchr(version, '.');
    return last_dot != NULL ? (unsigned)strtoul(last_dot + 1, NULL, 10) : 0u;
}

static void blink_task(void *arg)
{
    (void)arg;
    bool on = false;
    for (;;) {
        on = !on;
        if (on) {
            led_strip_set_pixel(strip, 0, colour.r * LED_BRIGHTNESS, colour.g * LED_BRIGHTNESS, colour.b * LED_BRIGHTNESS);
            led_strip_refresh(strip);
        } else {
            led_strip_clear(strip);
        }
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

void led_start(const char *version)
{
    const led_strip_config_t strip_config = {
        .strip_gpio_num = CONFIG_AIRFLASH_LED_GPIO,
        .max_leds = 1,
        .led_model = LED_MODEL_WS2812,
    };
    const led_strip_rmt_config_t rmt_config = { .resolution_hz = 10 * 1000 * 1000 };
    if (led_strip_new_rmt_device(&strip_config, &rmt_config, &strip) != ESP_OK) {
        ESP_LOGW(TAG, "no LED on GPIO %d", CONFIG_AIRFLASH_LED_GPIO);
        return;
    }
    unsigned index = patch_of(version) % (sizeof palette / sizeof palette[0]);
    colour = palette[index];
    ESP_LOGI(TAG, "version %s blinks %s", version, palette_names[index]);
    xTaskCreate(blink_task, "led", 2048, NULL, 2, NULL);
}

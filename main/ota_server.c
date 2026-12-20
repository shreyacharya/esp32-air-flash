/**
 * @file ota_server.c
 * @brief Streams the upload straight into the passive slot (sequential writes erase as
 *        they go). Nothing is written until ota_rules accepted the request and the image
 *        header; any failure aborts the slot, so a half-written image can never boot.
 */
#include "ota_server.h"

#include <stdio.h>
#include <string.h>

#include "esp_app_desc.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "health.h"
#include "mdns.h"
#include "ota_rules.h"
#include "wifi.h"

#define TOKEN_MAX_LEN 128u

static const char *TAG = "ota";
static SemaphoreHandle_t busy_lock;
static bool busy;
static uint8_t chunk[OTA_SERVER_CHUNK];   /* one upload at a time: busy guards it */

static const char *status_line(int status)
{
    switch (status) {
    case 200: return HTTPD_200;
    case 400: return HTTPD_400;
    case 401: return "401 Unauthorized";
    case 409: return "409 Conflict";
    case 411: return "411 Length Required";
    case 413: return "413 Payload Too Large";
    default:  return HTTPD_500;
    }
}

static esp_err_t send_json(httpd_req_t *req, int status, const char *body)
{
    httpd_resp_set_status(req, status_line(status));
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, body);
}

static esp_err_t send_error(httpd_req_t *req, int status, const char *text)
{
    char body[128];
    snprintf(body, sizeof body, "{\"ok\":false,\"error\":\"%s\"}", text);
    ESP_LOGW(TAG, "rejected (%d): %s", status, text);
    return send_json(req, status, body);
}

static esp_err_t version_handler(httpd_req_t *req)
{
    char body[192];
    snprintf(body, sizeof body,
             "{\"project\":\"esp32-air-flash\",\"version\":\"%s\",\"partition\":\"%s\",\"state\":\"%s\",\"uptime_s\":%lu}",
             esp_app_get_description()->version, esp_ota_get_running_partition()->label, health_state_name(),
             (unsigned long)(esp_timer_get_time() / 1000000));
    return send_json(req, 200, body);
}

static void restart_cb(void *arg)
{
    (void)arg;
    esp_restart();
}

static void schedule_restart(void)
{
    static esp_timer_handle_t timer;
    const esp_timer_create_args_t args = { .callback = restart_cb, .name = "restart" };
    if (timer == NULL && esp_timer_create(&args, &timer) != ESP_OK) {
        esp_restart();
    }
    esp_timer_start_once(timer, (uint64_t)OTA_SERVER_RESTART_DELAY_MS * 1000u);
}

/* Atomically check the request and claim the busy flag. */
static ota_verdict_t claim(httpd_req_t *req, const esp_partition_t *slot)
{
    char token[TOKEN_MAX_LEN + 1] = { 0 };
    bool has_token = httpd_req_get_hdr_value_str(req, "X-OTA-Token", token, sizeof token) == ESP_OK;
    xSemaphoreTake(busy_lock, portMAX_DELAY);
    const ota_request_t check = {
        .token = has_token ? token : NULL,
        .expected_token = CONFIG_AIRFLASH_OTA_TOKEN,
        .content_length = req->content_len > 0 ? (long)req->content_len : -1,
        .slot_size = slot != NULL ? slot->size : 0u,
        .busy = busy,
    };
    ota_verdict_t verdict = ota_check_request(&check);
    if (verdict == OTA_OK) {
        busy = true;
    }
    xSemaphoreGive(busy_lock);
    return verdict;
}

static void release(void)
{
    xSemaphoreTake(busy_lock, portMAX_DELAY);
    busy = false;
    xSemaphoreGive(busy_lock);
}

/* Receive exactly len bytes (or fewer at the end of the body); <0 on a socket error. */
static int recv_some(httpd_req_t *req, uint8_t *buf, size_t len)
{
    size_t got = 0;
    int timeouts = 0;
    while (got < len) {
        int n = httpd_req_recv(req, (char *)buf + got, len - got);
        if (n == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts < 3) {
            continue;
        }
        if (n <= 0) {
            return n == 0 ? (int)got : -1;
        }
        got += (size_t)n;
    }
    return (int)got;
}

static esp_err_t update_handler(httpd_req_t *req)
{
    const esp_partition_t *slot = esp_ota_get_next_update_partition(NULL);
    ota_verdict_t verdict = claim(req, slot);
    if (verdict != OTA_OK) {
        return send_error(req, ota_http_status(verdict), ota_verdict_text(verdict));
    }
    int64_t start_us = esp_timer_get_time();
    size_t total = req->content_len;
    size_t written = 0;
    esp_ota_handle_t handle = 0;
    bool begun = false;
    int status = 500;
    const char *error = "write failed";

    int n = recv_some(req, chunk, total < OTA_SERVER_CHUNK ? total : OTA_SERVER_CHUNK);
    if (n < 0) {
        error = "connection lost";
        goto fail;
    }
    verdict = ota_check_header(chunk, (size_t)n, CONFIG_IDF_FIRMWARE_CHIP_ID, esp_app_get_description()->project_name);
    if (verdict != OTA_OK) {
        status = ota_http_status(verdict);
        error = ota_verdict_text(verdict);
        goto fail;
    }
    ESP_LOGI(TAG, "receiving %u bytes into %s", (unsigned)total, slot->label);
    if (esp_ota_begin(slot, OTA_WITH_SEQUENTIAL_WRITES, &handle) != ESP_OK) {
        goto fail;
    }
    begun = true;
    while (n > 0) {
        if (esp_ota_write(handle, chunk, (size_t)n) != ESP_OK) {
            goto fail;
        }
        written += (size_t)n;
        if (written >= total) {
            break;
        }
        size_t want = total - written < OTA_SERVER_CHUNK ? total - written : OTA_SERVER_CHUNK;
        n = recv_some(req, chunk, want);
    }
    if (written != total) {
        error = "connection lost";
        goto fail;
    }
    begun = false;
    esp_err_t end = esp_ota_end(handle);   /* checks the image checksum and SHA-256 */
    if (end != ESP_OK) {
        status = 400;
        error = end == ESP_ERR_OTA_VALIDATE_FAILED ? "image failed validation" : "write failed";
        goto fail;
    }
    if (esp_ota_set_boot_partition(slot) != ESP_OK) {
        goto fail;
    }
    unsigned ms = (unsigned)((esp_timer_get_time() - start_us) / 1000);
    ESP_LOGI(TAG, "wrote %u bytes in %u ms, restarting into %s", (unsigned)written, ms, slot->label);
    char body[96];
    snprintf(body, sizeof body, "{\"ok\":true,\"bytes\":%u,\"ms\":%u}", (unsigned)written, ms);
    send_json(req, 200, body);
    schedule_restart();   /* busy stays set: no second upload before the restart */
    return ESP_OK;

fail:
    if (begun) {
        esp_ota_abort(handle);
    }
    ESP_LOGW(TAG, "aborted after %u of %u bytes", (unsigned)written, (unsigned)total);
    release();
    return send_error(req, status, error);
}

esp_err_t ota_server_start(void)
{
    busy_lock = xSemaphoreCreateMutex();

    ESP_ERROR_CHECK(mdns_init());
    ESP_ERROR_CHECK(mdns_hostname_set(WIFI_HOSTNAME));
    ESP_ERROR_CHECK(mdns_instance_name_set("esp32-air-flash"));
    ESP_ERROR_CHECK(mdns_service_add(NULL, "_http", "_tcp", 80, NULL, 0));
    ESP_LOGI(TAG, "mdns: %s.local", WIFI_HOSTNAME);

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 8192;
    config.recv_wait_timeout = 10;
    config.lru_purge_enable = true;
    httpd_handle_t server = NULL;
    esp_err_t err = httpd_start(&server, &config);
    if (err != ESP_OK) {
        return err;
    }
    const httpd_uri_t version = { .uri = "/version", .method = HTTP_GET, .handler = version_handler };
    const httpd_uri_t update = { .uri = "/update", .method = HTTP_POST, .handler = update_handler };
    httpd_register_uri_handler(server, &version);
    httpd_register_uri_handler(server, &update);
    ESP_LOGI(TAG, "listening on port %d", config.server_port);
    return ESP_OK;
}

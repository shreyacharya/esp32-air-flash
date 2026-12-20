/**
 * @file ota_rules.h
 * @brief Checks on an upload before a byte is written to flash. Portable C, host-tested.
 */
#ifndef OTA_RULES_H
#define OTA_RULES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define OTA_IMAGE_MAGIC        0xE9u   /* first byte of every ESP-IDF app image */
#define OTA_HEADER_MIN_LEN     112u    /* image header + app descriptor up to the end of project_name */
#define OTA_APP_DESC_OFFSET    32u     /* esp_app_desc_t follows the image and segment headers */
#define OTA_APP_DESC_MAGIC     0xABCD5432u
#define OTA_PROJECT_NAME_OFFSET 80u    /* esp_app_desc_t.project_name */
#define OTA_PROJECT_NAME_LEN   32u
#define OTA_CHIP_ID_OFFSET     12u     /* esp_image_header_t.chip_id, little-endian */

typedef enum {
    OTA_OK,
    OTA_ERR_TOKEN,       /* wrong, missing or unconfigured token */
    OTA_ERR_NO_LENGTH,   /* no Content-Length */
    OTA_ERR_TOO_BIG,     /* larger than the OTA slot */
    OTA_ERR_BAD_IMAGE,   /* not an app image for this chip */
    OTA_ERR_BUSY         /* another upload is running */
} ota_verdict_t;

typedef struct {
    const char *token;            /* X-OTA-Token from the request, NULL if absent */
    const char *expected_token;   /* configured token; empty rejects everything */
    long        content_length;   /* -1 when absent */
    size_t      slot_size;        /* size of the partition the image goes to */
    bool        busy;             /* an upload is already in progress */
} ota_request_t;

/** Checks in order: busy, token, length, size. */
ota_verdict_t ota_check_request(const ota_request_t *req);

/** first: the first bytes of the body; chip_id: ESP_CHIP_ID_* of this chip (S3 = 9, C3 = 5);
 *  project_name: the image must be built from this project (its app descriptor says so). */
ota_verdict_t ota_check_header(const uint8_t *first, size_t len, uint16_t chip_id, const char *project_name);

/** HTTP status for a verdict: 200, 401, 411, 413, 400, 409. */
int ota_http_status(ota_verdict_t v);

/** Short text for the JSON "error" field. */
const char *ota_verdict_text(ota_verdict_t v);

#endif /* OTA_RULES_H */

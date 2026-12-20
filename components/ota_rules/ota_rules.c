/**
 * @file ota_rules.c
 * @brief Upload checks. The token compare takes the same time wherever the first
 *        difference is, so the token cannot be guessed byte by byte from response times.
 */
#include "ota_rules.h"

#include <string.h>

static bool token_matches(const char *given, const char *expected)
{
    if (expected == NULL || expected[0] == '\0' || given == NULL) {
        return false;
    }
    size_t expected_len = strlen(expected);
    size_t given_len = strlen(given);
    unsigned char diff = (unsigned char)(given_len != expected_len);
    for (size_t i = 0; i < expected_len; i++) {
        unsigned char g = i < given_len ? (unsigned char)given[i] : 0u;
        diff |= (unsigned char)(g ^ (unsigned char)expected[i]);
    }
    return diff == 0u;
}

ota_verdict_t ota_check_request(const ota_request_t *req)
{
    if (req->busy) {
        return OTA_ERR_BUSY;
    }
    if (!token_matches(req->token, req->expected_token)) {
        return OTA_ERR_TOKEN;
    }
    if (req->content_length <= 0) {
        return OTA_ERR_NO_LENGTH;
    }
    if ((unsigned long)req->content_length > req->slot_size) {
        return OTA_ERR_TOO_BIG;
    }
    return OTA_OK;
}

ota_verdict_t ota_check_header(const uint8_t *first, size_t len, uint16_t chip_id)
{
    if (first == NULL || len < OTA_HEADER_MIN_LEN || first[0] != OTA_IMAGE_MAGIC) {
        return OTA_ERR_BAD_IMAGE;
    }
    uint16_t image_chip = (uint16_t)(first[OTA_CHIP_ID_OFFSET] | (first[OTA_CHIP_ID_OFFSET + 1u] << 8));
    return image_chip == chip_id ? OTA_OK : OTA_ERR_BAD_IMAGE;
}

int ota_http_status(ota_verdict_t v)
{
    switch (v) {
    case OTA_OK:            return 200;
    case OTA_ERR_TOKEN:     return 401;
    case OTA_ERR_NO_LENGTH: return 411;
    case OTA_ERR_TOO_BIG:   return 413;
    case OTA_ERR_BAD_IMAGE: return 400;
    case OTA_ERR_BUSY:      return 409;
    default:                return 500;
    }
}

const char *ota_verdict_text(ota_verdict_t v)
{
    switch (v) {
    case OTA_OK:            return "ok";
    case OTA_ERR_TOKEN:     return "bad token";
    case OTA_ERR_NO_LENGTH: return "Content-Length required";
    case OTA_ERR_TOO_BIG:   return "image larger than the OTA slot";
    case OTA_ERR_BAD_IMAGE: return "not an app image for this chip";
    case OTA_ERR_BUSY:      return "upload already in progress";
    default:                return "unknown error";
    }
}

/**
 * @file test_ota_rules.c
 * @brief Upload checks: token, length, size, busy, image header.
 */
#include <string.h>

#include "unity.h"
#include "ota_rules.h"

#define SLOT_SIZE 0x1E0000u
#define CHIP_S3   9u
#define CHIP_C3   5u

static ota_request_t req;
static uint8_t header[OTA_HEADER_MIN_LEN];
#define PROJECT "esp32-air-flash"

void setUp(void)
{
    req = (ota_request_t){ "secret-token", "secret-token", 1048576, SLOT_SIZE, false };
    memset(header, 0, sizeof header);
    header[0] = OTA_IMAGE_MAGIC;
    header[OTA_CHIP_ID_OFFSET] = CHIP_S3;
    header[OTA_CHIP_ID_OFFSET + 1] = 0;
    header[OTA_APP_DESC_OFFSET + 0] = 0x32;   /* ESP_APP_DESC_MAGIC_WORD 0xABCD5432, little-endian */
    header[OTA_APP_DESC_OFFSET + 1] = 0x54;
    header[OTA_APP_DESC_OFFSET + 2] = 0xCD;
    header[OTA_APP_DESC_OFFSET + 3] = 0xAB;
    memcpy(&header[OTA_PROJECT_NAME_OFFSET], PROJECT, sizeof PROJECT);
}

void tearDown(void) {}

static void valid_request_ok(void) { TEST_ASSERT_EQUAL(OTA_OK, ota_check_request(&req)); }

static void wrong_token_rejected(void)
{
    req.token = "secret-tokeN";
    TEST_ASSERT_EQUAL(OTA_ERR_TOKEN, ota_check_request(&req));
    req.token = "secret-token-longer";
    TEST_ASSERT_EQUAL(OTA_ERR_TOKEN, ota_check_request(&req));
    req.token = "secret";
    TEST_ASSERT_EQUAL(OTA_ERR_TOKEN, ota_check_request(&req));
}

static void missing_token_rejected(void)
{
    req.token = NULL;
    TEST_ASSERT_EQUAL(OTA_ERR_TOKEN, ota_check_request(&req));
}

static void empty_configured_token_rejects_all(void)
{
    req.expected_token = "";
    req.token = "";
    TEST_ASSERT_EQUAL(OTA_ERR_TOKEN, ota_check_request(&req));
    req.expected_token = NULL;
    TEST_ASSERT_EQUAL(OTA_ERR_TOKEN, ota_check_request(&req));
}

static void no_length_rejected(void)
{
    req.content_length = -1;
    TEST_ASSERT_EQUAL(OTA_ERR_NO_LENGTH, ota_check_request(&req));
    req.content_length = 0;
    TEST_ASSERT_EQUAL(OTA_ERR_NO_LENGTH, ota_check_request(&req));
}

static void too_big_rejected(void)
{
    req.content_length = (long)SLOT_SIZE + 1;
    TEST_ASSERT_EQUAL(OTA_ERR_TOO_BIG, ota_check_request(&req));
}

static void exact_slot_size_ok(void)
{
    req.content_length = (long)SLOT_SIZE;
    TEST_ASSERT_EQUAL(OTA_OK, ota_check_request(&req));
}

static void second_upload_while_busy_rejected(void)
{
    req.busy = true;
    TEST_ASSERT_EQUAL(OTA_ERR_BUSY, ota_check_request(&req));
    req.token = "wrong";   /* busy is reported first */
    TEST_ASSERT_EQUAL(OTA_ERR_BUSY, ota_check_request(&req));
}

static void header_ok_s3(void) { TEST_ASSERT_EQUAL(OTA_OK, ota_check_header(header, sizeof header, CHIP_S3, PROJECT)); }

static void header_wrong_magic_rejected(void)
{
    header[0] = 0x7F;
    TEST_ASSERT_EQUAL(OTA_ERR_BAD_IMAGE, ota_check_header(header, sizeof header, CHIP_S3, PROJECT));
}

static void header_wrong_chip_rejected(void)
{
    header[OTA_CHIP_ID_OFFSET] = CHIP_C3;
    TEST_ASSERT_EQUAL(OTA_ERR_BAD_IMAGE, ota_check_header(header, sizeof header, CHIP_S3, PROJECT));
    header[OTA_CHIP_ID_OFFSET] = CHIP_S3;
    header[OTA_CHIP_ID_OFFSET + 1] = 1;   /* high byte counts too: 0x0109 */
    TEST_ASSERT_EQUAL(OTA_ERR_BAD_IMAGE, ota_check_header(header, sizeof header, CHIP_S3, PROJECT));
}

static void header_too_short_rejected(void)
{
    TEST_ASSERT_EQUAL(OTA_ERR_BAD_IMAGE, ota_check_header(header, OTA_HEADER_MIN_LEN - 1u, CHIP_S3, PROJECT));
    TEST_ASSERT_EQUAL(OTA_ERR_BAD_IMAGE, ota_check_header(NULL, 0, CHIP_S3, PROJECT));
}

static void header_other_project_rejected(void)
{
    /* e.g. an IDF example built for the S3: it could not take the next update over Wi-Fi */
    memcpy(&header[OTA_PROJECT_NAME_OFFSET], "simple_ota\0\0\0\0\0\0", 16);
    TEST_ASSERT_EQUAL(OTA_ERR_BAD_IMAGE, ota_check_header(header, sizeof header, CHIP_S3, PROJECT));
}

static void header_without_app_descriptor_rejected(void)
{
    header[OTA_APP_DESC_OFFSET] = 0x00;
    TEST_ASSERT_EQUAL(OTA_ERR_BAD_IMAGE, ota_check_header(header, sizeof header, CHIP_S3, PROJECT));
}

static void status_codes(void)
{
    TEST_ASSERT_EQUAL_INT(200, ota_http_status(OTA_OK));
    TEST_ASSERT_EQUAL_INT(401, ota_http_status(OTA_ERR_TOKEN));
    TEST_ASSERT_EQUAL_INT(411, ota_http_status(OTA_ERR_NO_LENGTH));
    TEST_ASSERT_EQUAL_INT(413, ota_http_status(OTA_ERR_TOO_BIG));
    TEST_ASSERT_EQUAL_INT(400, ota_http_status(OTA_ERR_BAD_IMAGE));
    TEST_ASSERT_EQUAL_INT(409, ota_http_status(OTA_ERR_BUSY));
    TEST_ASSERT_EQUAL_STRING("bad token", ota_verdict_text(OTA_ERR_TOKEN));
    TEST_ASSERT_EQUAL_STRING("not an esp32-air-flash image for this chip", ota_verdict_text(OTA_ERR_BAD_IMAGE));
    TEST_ASSERT_EQUAL_STRING("upload already in progress", ota_verdict_text(OTA_ERR_BUSY));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(valid_request_ok);
    RUN_TEST(wrong_token_rejected);
    RUN_TEST(missing_token_rejected);
    RUN_TEST(empty_configured_token_rejects_all);
    RUN_TEST(no_length_rejected);
    RUN_TEST(too_big_rejected);
    RUN_TEST(exact_slot_size_ok);
    RUN_TEST(second_upload_while_busy_rejected);
    RUN_TEST(header_ok_s3);
    RUN_TEST(header_wrong_magic_rejected);
    RUN_TEST(header_wrong_chip_rejected);
    RUN_TEST(header_too_short_rejected);
    RUN_TEST(header_other_project_rejected);
    RUN_TEST(header_without_app_descriptor_rejected);
    RUN_TEST(status_codes);
    return UNITY_END();
}

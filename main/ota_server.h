/**
 * @file ota_server.h
 * @brief HTTP server: GET /version, POST /update (raw .bin, X-OTA-Token header), mDNS name.
 */
#ifndef OTA_SERVER_H
#define OTA_SERVER_H

#include "esp_err.h"

#define OTA_SERVER_RESTART_DELAY_MS 300u   /* lets the 200 response reach the PC first */
#define OTA_SERVER_CHUNK            4096u

esp_err_t ota_server_start(void);

#endif /* OTA_SERVER_H */

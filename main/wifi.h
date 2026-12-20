/**
 * @file wifi.h
 * @brief Wi-Fi station with the SSID and password from Kconfig; reconnects on its own.
 */
#ifndef WIFI_H
#define WIFI_H

#include <stdbool.h>
#include <stdint.h>

#define WIFI_HOSTNAME "esp32-ota"

/** Start Wi-Fi and wait for an IP address. Returns false on timeout (Wi-Fi keeps trying). */
bool wifi_connect_blocking(uint32_t timeout_ms);

#endif /* WIFI_H */

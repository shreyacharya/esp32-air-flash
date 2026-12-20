/**
 * @file health.h
 * @brief Rollback guard: a freshly updated image must prove it works within
 *        HEALTH_TIMEOUT_MS, or the bootloader goes back to the previous image.
 */
#ifndef HEALTH_H
#define HEALTH_H

#define HEALTH_TIMEOUT_MS 30000u

/** Call first in app_main: arms the rollback timer if this image is on trial. */
void health_start(void);

/** Call once Wi-Fi is up and the upload server runs: keeps this image. */
void health_report_ok(void);

/** "pending", "valid", or another otadata state name, for /version. */
const char *health_state_name(void);

#endif /* HEALTH_H */

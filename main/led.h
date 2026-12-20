/**
 * @file led.h
 * @brief Blinks the on-board RGB LED at 1 Hz in a colour chosen by the version's patch
 *        number, so every update is visible from across the desk.
 */
#ifndef LED_H
#define LED_H

void led_start(const char *version);

#endif /* LED_H */

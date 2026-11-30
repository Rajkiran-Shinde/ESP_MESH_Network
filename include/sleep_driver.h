#ifndef SLEEP_DRIVER_H
#define SLEEP_DRIVER_H

#include <stdint.h>

/**
 * @brief Handles cold-boot vs. Deep Sleep GPIO wakeup confirmation.
 *
 * Must be called at the very start of app_main() after led_driver_init().
 * Releases sleep GPIO holds, verifies the long-hold wake confirmation on PIN_BTN
 * with LED progress feedback, or returns to Deep Sleep on accidental taps.
 *
 * @param confirm_hold_ms Required button hold duration (ms) to confirm active wake.
 */
void sleep_driver_handle_wake(uint32_t confirm_hold_ms);

/**
 * @brief Configures wake GPIO pull-ups, holds output pins, and enters Deep Sleep.
 *
 * Caller (main.c) must suspend active mesh tasks and stop ESP-NOW / Wi-Fi
 * before calling this function. Does not return.
 */
void sleep_driver_enter(void) __attribute__((noreturn));

#endif // SLEEP_DRIVER_H
#ifndef BUTTON_DRIVER_H
#define BUTTON_DRIVER_H

#include <stdbool.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

/**
 * @brief Initializes the push button with negative-edge GPIO interrupt and FreeRTOS queue.
 * 
 * @return esp_err_t ESP_OK on success, or error code on failure.
 */
esp_err_t button_driver_init(void);

/**
 * @brief Blocks the calling FreeRTOS task until a debounced button press occurs.
 * 
 * Uses an interrupt-driven queue notification combined with a non-blocking software
 * debounce filter (vTaskDelay) to eliminate mechanical contact chatter.
 * 
 * @param ticks_to_wait Maximum FreeRTOS ticks to wait for a button press (e.g. portMAX_DELAY).
 * @return true if a verified physical press occurred, false on timeout.
 */
bool button_wait_for_press(TickType_t ticks_to_wait);

/** @brief Button event classification returned by button_wait_for_event(). */
typedef enum {
    BUTTON_EVENT_SHORT_PRESS = 0,   // Press released before long-hold threshold
    BUTTON_EVENT_LONG_HOLD = 1      // Press held >= MESH_BTN_LONG_HOLD_MS
} button_event_t;

/** @brief Waits for a debounced press, then classifies it as short press or long hold.
 * After a debounced press is confirmed, measures how long D2 stays active-LOW.
 * If held >= MESH_BTN_LONG_HOLD_MS, reports BUTTON_EVENT_LONG_HOLD; otherwise
 * reports BUTTON_EVENT_SHORT_PRESS. Waits for button release before returning so
 * a single press is not immediately re-triggered. Yields to other FreeRTOS tasks
 * while polling (never busy-loops).
 *
 * @param ticks_to_wait Maximum FreeRTOS ticks to wait for the initial press.
 * @param out_event Output classification (SHORT_PRESS or LONG_HOLD).
 * @return true on a classified event, false on timeout.
 */
bool button_wait_for_event(TickType_t ticks_to_wait, button_event_t *out_event);

/** @brief Verifies D2 is held active-LOW for the full hold_ms duration.
 * Used after a GPIO wakeup from Deep Sleep to confirm an intentional wake
 * (accidental taps release early and return to Deep Sleep). Yields between polls.
 *
 * @param hold_ms Required hold duration in milliseconds.
 * @return true if held for the full duration, false if released early.
 */
bool button_verify_hold(uint32_t hold_ms);

#endif // BUTTON_DRIVER_H

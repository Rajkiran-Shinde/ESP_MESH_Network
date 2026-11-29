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

#endif // BUTTON_DRIVER_H

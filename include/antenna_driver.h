#ifndef ANTENNA_DRIVER_H
#define ANTENNA_DRIVER_H

#include "esp_err.h"

/**
 * @brief Supported RF antenna paths on the Seeed XIAO ESP32-C6.
 */
typedef enum {
    ANTENNA_ONBOARD_PCB  = 0,  // GPIO3 = 0, GPIO14 = 0 (Default ceramic chip antenna)
    ANTENNA_EXTERNAL_UFL = 1   // GPIO3 = 0, GPIO14 = 1 (External U.FL antenna connector)
} mesh_antenna_t;

/**
 * @brief Initializes the RF switch GPIOs and selects the initial antenna path.
 * 
 * @param default_ant The antenna path to activate immediately upon boot.
 * @return esp_err_t ESP_OK on success, or an ESP-IDF GPIO error code.
 */
esp_err_t antenna_driver_init(mesh_antenna_t default_ant);

/**
 * @brief Switches the active RF path between the onboard ceramic and external U.FL antenna.
 * 
 * @param ant Target antenna path.
 * @return esp_err_t ESP_OK on success, or ESP_ERR_INVALID_ARG if an invalid enum is passed.
 */
esp_err_t antenna_select(mesh_antenna_t ant);

/**
 * @brief Reads the hardware state to verify which antenna path is currently active.
 * 
 * @return mesh_antenna_t The currently active antenna configuration.
 */
mesh_antenna_t antenna_get_active(void);

#endif // ANTENNA_DRIVER_H
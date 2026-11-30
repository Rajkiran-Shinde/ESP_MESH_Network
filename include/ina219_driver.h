#ifndef INA219_DRIVER_H
#define INA219_DRIVER_H

#include <stdbool.h>
#include "esp_err.h"
#include "mesh_types.h"

/**
 * @brief Initializes the ESP-IDF v5.5 I2C master bus on GPIO22/23 and configures the INA219.
 * 
 * If the physical sensor is not present, logs a warning and marks sensor_present = false
 * without halting the system.
 * 
 * @return esp_err_t ESP_OK on success or graceful fallback.
 */
esp_err_t ina219_driver_init(void);

/**
 * @brief Reads current, voltage, and power telemetry from the INA219 sensor.
 * 
 * If the sensor is absent, returns sensor_present = false and zeroed telemetry.
 * 
 * @param out_data Output telemetry structure.
 * @return esp_err_t ESP_OK on success.
 */
esp_err_t ina219_read(battery_telemetry_t *out_data);

/**
 * @brief Returns whether the INA219 sensor is actively present and responding on I2C.
 */
bool ina219_is_present(void);

#endif // INA219_DRIVER_H

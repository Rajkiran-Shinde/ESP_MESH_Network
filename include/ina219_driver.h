#ifndef INA219_DRIVER_H
#define INA219_DRIVER_H

#include <stdbool.h>
#include "esp_err.h"
#include "mesh_types.h"

/**
 * @brief Battery State of Charge (SoC) and State of Health (SoH) telemetry.
 */
typedef struct {
    bool valid;                     // True if INA219 is present and battery voltage is in valid range
    float soc_percent;              // State of Charge (0.0% to 100.0%)
    float soh_percent;              // State of Health (0.0% to 100.0%)
    float ocv_v;                    // Compensated Open-Circuit Voltage (V)
    float internal_resistance_ohm;  // Estimated DC internal resistance (Ohms)
    float remaining_mah;            // Estimated remaining charge (mAh)
} battery_health_t;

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
 * Also updates the internal Coulomb Counter, OCV estimator, and SoH resistance model.
 * If the sensor is absent, returns sensor_present = false and zeroed telemetry.
 * 
 * @param out_data Output telemetry structure.
 * @return esp_err_t ESP_OK on success.
 */
esp_err_t ina219_read(battery_telemetry_t *out_data);

/**
 * @brief Retrieves the latest computed State of Charge (SoC) and State of Health (SoH).
 * 
 * @param out_health Output SoC/SoH structure.
 * @return esp_err_t ESP_OK on success, ESP_ERR_INVALID_ARG if out_health is NULL.
 */
esp_err_t ina219_get_battery_health(battery_health_t *out_health);

/**
 * @brief Returns whether the INA219 sensor is actively present and responding on I2C.
 */
bool ina219_is_present(void);

#endif // INA219_DRIVER_H
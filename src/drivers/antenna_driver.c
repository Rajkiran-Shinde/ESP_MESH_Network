#include "antenna_driver.h"
#include "pin_config.h"

#include "driver/gpio.h"
#include "esp_log.h"

static const char *TAG = "ANT_DRIVER";
static bool s_is_initialized = false;

esp_err_t antenna_driver_init(mesh_antenna_t default_ant)
{
    gpio_config_t rf_cfg = {
        .pin_bit_mask = (1ULL << PIN_RF_SWITCH_EN) | (1ULL << PIN_RF_ANT_SELECT),
        .mode = GPIO_MODE_INPUT_OUTPUT, // Input+Output allows gpio_get_level() readback
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };

    esp_err_t err = gpio_config(&rf_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to configure RF switch GPIOs: %s", esp_err_to_name(err));
        return err;
    }

    // Power ON the SPDT RF switch IC (Active-LOW)
    gpio_set_level(PIN_RF_SWITCH_EN, 0);
    s_is_initialized = true;

    return antenna_select(default_ant);
}

esp_err_t antenna_select(mesh_antenna_t ant)
{
    if (!s_is_initialized) {
        ESP_LOGE(TAG, "Driver not initialized. Call antenna_driver_init() first.");
        return ESP_ERR_INVALID_STATE;
    }

    if (ant == ANTENNA_ONBOARD_PCB) {
        gpio_set_level(PIN_RF_ANT_SELECT, 0);
        ESP_LOGI(TAG, "Switched to ONBOARD PCB ANTENNA (GPIO3=0, GPIO14=0)");
        return ESP_OK;
    } 
    else if (ant == ANTENNA_EXTERNAL_UFL) {
        gpio_set_level(PIN_RF_ANT_SELECT, 1);
        ESP_LOGW(TAG, "Switched to EXTERNAL U.FL ANTENNA (GPIO3=0, GPIO14=1) - Ensure antenna is connected!");
        return ESP_OK;
    }

    ESP_LOGE(TAG, "Invalid antenna selection: %d", ant);
    return ESP_ERR_INVALID_ARG;
}

mesh_antenna_t antenna_get_active(void)
{
    int level = gpio_get_level(PIN_RF_ANT_SELECT);
    return (level == 1) ? ANTENNA_EXTERNAL_UFL : ANTENNA_ONBOARD_PCB;
}
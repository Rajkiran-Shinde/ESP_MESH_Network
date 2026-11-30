#include "ina219_driver.h"
#include "pin_config.h"
#include "config.h"

#include <string.h>
#include "driver/i2c_master.h"
#include "esp_log.h"

static const char *TAG = "INA219";

#define INA219_REG_CONFIG          0x00
#define INA219_REG_SHUNTVOLTAGE    0x01
#define INA219_REG_BUSVOLTAGE      0x02
#define INA219_REG_POWER           0x03
#define INA219_REG_CURRENT         0x04
#define INA219_REG_CALIBRATION     0x05

#define INA219_CONFIG_DEFAULT      0x399F  // 32V Range, +/-320mV Shunt, 12-bit ADC, Continuous
#define INA219_CALIBRATION_VALUE   4096    // 0.1 ohm shunt, 2A max range

static i2c_master_bus_handle_t s_bus_handle = NULL;
static i2c_master_dev_handle_t s_dev_handle = NULL;
static bool s_sensor_present = false;

esp_err_t ina219_driver_init(void)
{
    if (s_bus_handle == NULL) {
        i2c_master_bus_config_t bus_cfg = {
            .i2c_port = -1,
            .sda_io_num = PIN_I2C_SDA,
            .scl_io_num = PIN_I2C_SCL,
            .clk_source = I2C_CLK_SRC_DEFAULT,
            .glitch_ignore_cnt = 7,
            .flags.enable_internal_pullup = true,
        };

        esp_err_t ret = i2c_new_master_bus(&bus_cfg, &s_bus_handle);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Failed to create I2C master bus: %s", esp_err_to_name(ret));
            return ret;
        }
    }

    // Probe the sensor address with a 50ms timeout
    esp_err_t probe_ret = i2c_master_probe(s_bus_handle, MESH_INA219_I2C_ADDR, 50);
    if (probe_ret != ESP_OK) {
        ESP_LOGW(TAG, "INA219 not detected at 0x%02X (%s). System running without battery telemetry.",
                 MESH_INA219_I2C_ADDR, esp_err_to_name(probe_ret));
        s_sensor_present = false;
        return ESP_OK; // Graceful fallback: nodes without INA219 boot normally
    }

    if (s_dev_handle == NULL) {
        i2c_device_config_t dev_cfg = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = MESH_INA219_I2C_ADDR,
            .scl_speed_hz = MESH_INA219_I2C_FREQ_HZ,
        };

        esp_err_t ret = i2c_master_bus_add_device(s_bus_handle, &dev_cfg, &s_dev_handle);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Failed to add INA219 I2C device: %s", esp_err_to_name(ret));
            return ret;
        }
    }

    // Write Calibration Register
    uint8_t cal_buf[3] = {
        INA219_REG_CALIBRATION,
        (uint8_t)((INA219_CALIBRATION_VALUE >> 8) & 0xFF),
        (uint8_t)(INA219_CALIBRATION_VALUE & 0xFF)
    };
    esp_err_t ret = i2c_master_transmit(s_dev_handle, cal_buf, sizeof(cal_buf), 50);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Failed to write calibration register: %s", esp_err_to_name(ret));
        s_sensor_present = false;
        return ESP_OK;
    }

    // Write Configuration Register
    uint8_t cfg_buf[3] = {
        INA219_REG_CONFIG,
        (uint8_t)((INA219_CONFIG_DEFAULT >> 8) & 0xFF),
        (uint8_t)(INA219_CONFIG_DEFAULT & 0xFF)
    };
    ret = i2c_master_transmit(s_dev_handle, cfg_buf, sizeof(cfg_buf), 50);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Failed to write config register: %s", esp_err_to_name(ret));
        s_sensor_present = false;
        return ESP_OK;
    }

    s_sensor_present = true;
    ESP_LOGI(TAG, "INA219 power telemetry initialized at I2C 0x%02X (32V/2A range)", MESH_INA219_I2C_ADDR);
    return ESP_OK;
}

bool ina219_is_present(void)
{
    return s_sensor_present;
}

esp_err_t ina219_read(battery_telemetry_t *out_data)
{
    if (out_data == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(out_data, 0, sizeof(battery_telemetry_t));

    if (!s_sensor_present || s_dev_handle == NULL) {
        out_data->sensor_present = false;
        return ESP_OK;
    }

    uint8_t reg_addr;
    uint8_t rx_buf[2] = {0};

    // 1. Read Shunt Voltage (Register 0x01)
    reg_addr = INA219_REG_SHUNTVOLTAGE;
    esp_err_t err = i2c_master_transmit_receive(s_dev_handle, &reg_addr, 1, rx_buf, 2, 50);
    if (err != ESP_OK) {
        out_data->sensor_present = false;
        return err;
    }
    int16_t shunt_raw = (int16_t)((rx_buf[0] << 8) | rx_buf[1]);
    float shunt_mv = shunt_raw * 0.01f; // 10 uV per LSB

    // 2. Read Bus Voltage (Register 0x02)
    reg_addr = INA219_REG_BUSVOLTAGE;
    err = i2c_master_transmit_receive(s_dev_handle, &reg_addr, 1, rx_buf, 2, 50);
    if (err != ESP_OK) {
        out_data->sensor_present = false;
        return err;
    }
    uint16_t bus_raw = (uint16_t)((rx_buf[0] << 8) | rx_buf[1]);
    float bus_v = ((bus_raw >> 3) * 4) / 1000.0f; // 4 mV per LSB

    // Calculate current and power accurately using Ohm's Law (0.1 ohm precision shunt)
    float current_ma = shunt_mv * 10.0f;
    float power_mw = bus_v * current_ma;

    out_data->sensor_present = true;
    out_data->bus_voltage_v = bus_v;
    out_data->shunt_voltage_mv = shunt_mv;
    out_data->current_ma = current_ma;
    out_data->power_mw = power_mw;

    return ESP_OK;
}

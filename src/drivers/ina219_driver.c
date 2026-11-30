#include "ina219_driver.h"
#include "pin_config.h"
#include "config.h"

#include <string.h>
#include <math.h>
#include "driver/i2c_master.h"
#include "esp_timer.h"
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

// Internal SoC & SoH estimator state
static bool s_estimator_initialized = false;
static int64_t s_last_sample_us = 0;
static float s_soc_pct = 100.0f;
static float s_soh_pct = 100.0f;
static float s_r_int_ohm = MESH_BAT_R_INT_NEW_OHM;
static float s_prev_bus_v = 0.0f;
static float s_prev_current_ma = 0.0f;
static float s_last_ocv_v = 0.0f;

static float clampf(float val, float min_val, float max_val)
{
    if (val < min_val) return min_val;
    if (val > max_val) return max_val;
    return val;
}

/**
 * @brief Piecewise-linear OCV-to-SoC lookup for a 1S Li-ion / LiPo cell.
 */
static float ocv_to_soc(float ocv_v)
{
    // Anchor points: {Voltage (V), SoC (%)}
    static const float table[][2] = {
        {3.00f,   0.0f},
        {3.30f,   5.0f},
        {3.50f,  10.0f},
        {3.62f,  20.0f},
        {3.70f,  30.0f},
        {3.75f,  40.0f},
        {3.80f,  50.0f},
        {3.85f,  60.0f},
        {3.92f,  70.0f},
        {4.00f,  80.0f},
        {4.10f,  90.0f},
        {4.20f, 100.0f}
    };
    const int n = sizeof(table) / sizeof(table[0]);

    if (ocv_v <= table[0][0]) return 0.0f;
    if (ocv_v >= table[n - 1][0]) return 100.0f;

    for (int i = 0; i < n - 1; i++) {
        if (ocv_v >= table[i][0] && ocv_v <= table[i + 1][0]) {
            float span_v = table[i + 1][0] - table[i][0];
            float frac = (ocv_v - table[i][0]) / span_v;
            return table[i][1] + frac * (table[i + 1][1] - table[i][1]);
        }
    }
    return 100.0f;
}

/**
 * @brief Updates Coulomb-counted SoC and internal-resistance-based SoH on every sample.
 */
static void update_soc_soh(float bus_v, float current_ma)
{
    int64_t now_us = esp_timer_get_time();

    // Estimate Open-Circuit Voltage: V_ocv = V_terminal + I_discharge * R_int
    float current_a = current_ma / 1000.0f;
    float ocv_v = bus_v + (current_a * s_r_int_ohm);
    s_last_ocv_v = ocv_v;

    if (!s_estimator_initialized) {
        s_soc_pct = ocv_to_soc(ocv_v);
        s_r_int_ohm = MESH_BAT_R_INT_NEW_OHM;
        s_soh_pct = 100.0f;
        s_prev_bus_v = bus_v;
        s_prev_current_ma = current_ma;
        s_last_sample_us = now_us;
        s_estimator_initialized = true;
        return;
    }

    // 1. Coulomb Counting: integrate dQ = I * dt
    float dt_hours = (float)(now_us - s_last_sample_us) / 3600000000.0f;
    if (dt_hours > 0.0f && dt_hours < 1.0f) {
        float used_mah = current_ma * dt_hours; // Positive current = discharge
        float delta_soc = (used_mah / MESH_BAT_NOMINAL_CAP_MAH) * 100.0f;
        s_soc_pct = clampf(s_soc_pct - delta_soc, 0.0f, 100.0f);
    }

    // 2. Gentle OCV drift correction when load current is low/resting
    if (fabsf(current_ma) <= MESH_BAT_IDLE_CURRENT_MA) {
        float ocv_soc = ocv_to_soc(ocv_v);
        s_soc_pct = (0.95f * s_soc_pct) + (0.05f * ocv_soc);
    }

    // 3. SoH via DC Internal Resistance (dV / dI) during load step transitions (>= 30 mA step)
    float di_a = (current_ma - s_prev_current_ma) / 1000.0f;
    float dv_v = s_prev_bus_v - bus_v; // Voltage drops when discharge current increases
    if (fabsf(di_a) >= 0.030f && (dv_v / di_a) > 0.005f && (dv_v / di_a) < 2.0f) {
        float measured_r = dv_v / di_a;
        // EMA smoothing to reject ADC noise
        s_r_int_ohm = (0.85f * s_r_int_ohm) + (0.15f * measured_r);

        float r_span = MESH_BAT_R_INT_EOL_OHM - MESH_BAT_R_INT_NEW_OHM;
        if (r_span > 0.0f) {
            float degradation = (s_r_int_ohm - MESH_BAT_R_INT_NEW_OHM) / r_span;
            s_soh_pct = clampf((1.0f - degradation) * 100.0f, 0.0f, 100.0f);
        }
    }

    s_prev_bus_v = bus_v;
    s_prev_current_ma = current_ma;
    s_last_sample_us = now_us;
}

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
    s_estimator_initialized = false;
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

    // Update internal SoC and SoH state
    update_soc_soh(bus_v, current_ma);

    return ESP_OK;
}

esp_err_t ina219_get_battery_health(battery_health_t *out_health)
{
    if (out_health == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(out_health, 0, sizeof(battery_health_t));

    if (!s_sensor_present) {
        out_health->valid = false;
        return ESP_OK;
    }

    // If no sample has been taken yet, perform one read to initialize the estimator
    if (!s_estimator_initialized) {
        battery_telemetry_t tmp;
        esp_err_t err = ina219_read(&tmp);
        if (err != ESP_OK || !tmp.sensor_present) {
            out_health->valid = false;
            return err;
        }
    }

    out_health->valid = true;
    out_health->soc_percent = s_soc_pct;
    out_health->soh_percent = s_soh_pct;
    out_health->ocv_v = s_last_ocv_v;
    out_health->internal_resistance_ohm = s_r_int_ohm;
    out_health->remaining_mah = (s_soc_pct / 100.0f) * MESH_BAT_NOMINAL_CAP_MAH;

    return ESP_OK;
}
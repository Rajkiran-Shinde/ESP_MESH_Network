#ifndef CONFIG_H
#define CONFIG_H

#include <stdint.h>

/**
 * @brief Mesh Network Global Configuration Parameters (Stage 5 - Deep Sleep & Measurement)
 */

// Wireless RF & Wi-Fi configuration
#define MESH_WIFI_CHANNEL              6
#define MESH_MAGIC_BYTE                0xA5
#define MESH_MAX_PAYLOAD               180

// Queue depths for FreeRTOS event decoupling
#define MESH_RX_QUEUE_LEN              16
#define MESH_TX_QUEUE_LEN              16

// Node Identity & Mesh Table Configuration
#define MESH_MAX_NODES                 10
#define MESH_BROADCAST_ID              0xFFFFFFFFUL
#define MESH_INVALID_ID                0x00000000UL
#define MESH_NODE_TIMEOUT_MS           10000       // 10s without packets transitions node to OFFLINE
#define MESH_STATUS_CHECK_MS           2000        // Housekeeping check interval (2s)

// Timing parameters (in milliseconds)
#define MESH_HELLO_INTERVAL_MS         5000
#define MESH_BTN_DEBOUNCE_MS           50
#define MESH_BTN_LONG_HOLD_MS          2000        // Press-and-hold threshold (ms) to enter/exit Deep Sleep
#define MESH_BTN_POLL_INTERVAL_MS      20          // Non-blocking poll interval while tracking hold
#define MESH_BTN_HOLD_BLINK_MS         200         // LED toggle cadence during sleep hold charge
#define MESH_BTN_WAKE_BLINK_MS         150         // LED toggle cadence during wake confirmation hold
#define MESH_BTN_RELEASE_TIMEOUT_MS    5000        // Safety timeout waiting for button release
#define MESH_BEACON_PULSE_MS           50

// Stage 4: Measurement System & Link Metrics Configuration
#define MESH_INA219_I2C_ADDR           0x40
#define MESH_INA219_I2C_FREQ_HZ        100000      // 100 kHz Standard I2C
#define MESH_PROBE_PENDING_MAX         16          // In-flight probe RTT tracking ring buffer depth
#define MESH_PROBE_TIMEOUT_MS          500         // Probe RTT expiration timeout
#define MESH_RSSI_EMA_ALPHA            0.3f        // Exponential Moving Average smoothing factor
#define MESH_ETX_MAX                   99.9f       // Maximum clamped ETX value
#define MESH_PROBE_BURST_COUNT         20          // Number of packets in a button-triggered probe burst
#define MESH_PROBE_BURST_INTERVAL_MS   50          // Delay between burst probes (50ms)

// Stage 4/5: Forward PDR sliding window & ETX sentinels
#define MESH_PDR_WINDOW_SIZE           20          // Sliding-window depth: last N expected packets per peer for PDR_F
#define MESH_ETX_INF                   99.99f      // ETX sentinel when the link is dead (either PDR approaches 0)

// Broadcast MAC address
#define MESH_BROADCAST_MAC             {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}

// Stage 5: Battery SoC & SoH Estimation Parameters (1S Li-ion / LiPo defaults)
#define MESH_BAT_NOMINAL_CAP_MAH       1200.0f     // Nominal battery capacity in mAh
#define MESH_BAT_V_EMPTY               3.00f       // 0% SoC cutoff voltage (V)
#define MESH_BAT_V_FULL                4.20f       // 100% SoC full-charge voltage (V)
#define MESH_BAT_R_INT_NEW_OHM         0.080f      // Fresh cell internal resistance (80 mOhm -> 100% SoH)
#define MESH_BAT_R_INT_EOL_OHM         0.300f      // End-of-life internal resistance (300 mOhm -> 0% SoH)
#define MESH_BAT_IDLE_CURRENT_MA       15.0f       // Threshold below which OCV drift correction applies

// Low-Battery Warning Configuration (Stage 5)
#define MESH_BAT_LOW_VOLTAGE_V         3.20f       // Trigger dual-LED warning below 3.20 V
#define MESH_BAT_RECOVER_VOLTAGE_V     3.30f       // Clear warning once voltage recovers above 3.30 V (hysteresis)
#define MESH_BAT_LOW_BLINK_MS          250         // Dual-LED (D0 + D1) toggle interval during low-battery alert

#endif // CONFIG_H
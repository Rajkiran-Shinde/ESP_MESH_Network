#ifndef CONFIG_H
#define CONFIG_H

#include <stdint.h>

/**
 * @brief Mesh Network Global Configuration Parameters (Stage 3 - Node Identity)
 */

// Wireless RF & Wi-Fi configuration
#define MESH_WIFI_CHANNEL          6
#define MESH_MAGIC_BYTE            0xA5
#define MESH_MAX_PAYLOAD           180

// Queue depths for FreeRTOS event decoupling
#define MESH_RX_QUEUE_LEN          16
#define MESH_TX_QUEUE_LEN          16

// Node Identity & Mesh Table Configuration
#define MESH_MAX_NODES             10
#define MESH_BROADCAST_ID          0xFFFFFFFFUL
#define MESH_INVALID_ID            0x00000000UL
#define MESH_NODE_TIMEOUT_MS       10000       // 10s without packets transitions node to OFFLINE
#define MESH_STATUS_CHECK_MS       2000        // Housekeeping check interval (2s)

// Timing parameters (in milliseconds)
#define MESH_HELLO_INTERVAL_MS     3000
#define MESH_BTN_DEBOUNCE_MS       50
#define MESH_BEACON_PULSE_MS       50

// Broadcast MAC address
#define MESH_BROADCAST_MAC         {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}

#endif // CONFIG_H

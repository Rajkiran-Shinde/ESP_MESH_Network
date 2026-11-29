#ifndef MESH_TYPES_H
#define MESH_TYPES_H

#include <stdint.h>
#include <stdbool.h>
#include "config.h"

/**
 * @brief Packet type identifiers for the mesh protocol
 */
typedef enum {
    PKT_TYPE_HELLO = 0x01,  // Beacon / neighbor discovery
    PKT_TYPE_DATA  = 0x02,  // Application data payload
    PKT_TYPE_ACK   = 0x03,  // Explicit acknowledgement
    PKT_TYPE_CMD   = 0x04   // Remote command execution
} mesh_pkt_type_t;

/**
 * @brief Commands supported within PKT_TYPE_CMD packets
 */
typedef enum {
    CMD_TOGGLE_LED = 0x01   // Toggle state of target LED
} mesh_cmd_type_t;

/**
 * @brief Command payload structure
 */
typedef struct __attribute__((packed)) {
    uint8_t cmd_type;       // mesh_cmd_type_t
    uint8_t target_led;     // 0 for LED_ID_0, 1 for LED_ID_1
} mesh_cmd_payload_t;

/**
 * @brief Wire-format packet structure exchanged over ESP-NOW
 */
typedef struct __attribute__((packed)) {
    uint8_t  magic;                         // Protocol validation byte (0xA5)
    uint8_t  type;                          // Packet type (mesh_pkt_type_t)
    uint16_t seq_num;                       // Monotonic sequence number
    uint8_t  src_mac[6];                    // Transmitting node MAC
    uint8_t  dst_mac[6];                    // Destination MAC or broadcast
    uint8_t  payload_len;                   // Length of active payload bytes
    uint8_t  payload[MESH_MAX_PAYLOAD];     // Application payload
} mesh_packet_t;

/**
 * @brief FreeRTOS RX queue decoupling item
 * Passed from the non-blocking ESP-NOW receive callback to the RX task.
 */
typedef struct {
    uint8_t src_mac[6];                     // Sender MAC address
    int8_t  rssi;                           // Received Signal Strength Indicator (dBm)
    mesh_packet_t packet;                   // Validated packet payload
} rx_queue_item_t;

#endif // MESH_TYPES_H

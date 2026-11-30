#ifndef MESH_TYPES_H
#define MESH_TYPES_H

#include <stdint.h>
#include <stdbool.h>
#include "config.h"

/**
 * @brief Packet type identifiers for the mesh protocol
 */
typedef enum {
    PKT_TYPE_HELLO     = 0x01,  // Beacon / neighbor discovery
    PKT_TYPE_DATA      = 0x02,  // Application data payload
    PKT_TYPE_ACK       = 0x03,  // Explicit acknowledgement
    PKT_TYPE_CMD       = 0x04,  // Remote command execution
    PKT_TYPE_PROBE     = 0x05,  // Link quality measurement probe (Stage 4)
    PKT_TYPE_PROBE_ACK = 0x06   // Link quality measurement probe response (Stage 4)
} mesh_pkt_type_t;

/**
 * @brief Commands supported within PKT_TYPE_CMD packets
 */
typedef enum {
    CMD_TOGGLE_LED = 0x01,       // Toggle state of target LED (target_led: 0=LED_ID_0, 1=LED_ID_1, 2=LED_ID_BLUE)
    CMD_TOGGLE_BLUE_LED = 0x02   // Toggle onboard BLUE LED (carried inside PKT_TYPE_PROBE probe_cmd)
} mesh_cmd_type_t;

/**
 * @brief Command payload structure
 */
typedef struct __attribute__((packed)) {
    uint8_t cmd_type;       // mesh_cmd_type_t
    uint8_t target_led;     // 0 for LED_ID_0, 1 for LED_ID_1, 2 for LED_ID_BLUE
} mesh_cmd_payload_t;

/**
 * @brief Stage 4: Probe packet payload carrying burst indexing & battery telemetry
 */
typedef struct __attribute__((packed)) {
    uint32_t probe_batch_id;    // Unique burst sequence/session identifier
    uint16_t probe_idx;         // Current probe index (1..probe_total)
    uint16_t probe_total;       // Total probes in this measurement burst
    uint16_t bus_voltage_mv;    // Local battery/bus voltage in millivolts
    int16_t  current_ma;        // Local current draw in milliamperes
    uint8_t  probe_cmd;         // mesh_cmd_type_t command carried inside the probe
                                // (0 = none, CMD_TOGGLE_BLUE_LED = toggle remote BLUE LED)
} probe_payload_t;

/**
 * @brief Stage 4: Probe ACK packet payload carrying RTT reflection, remote RSSI, and remote telemetry
 */
typedef struct __attribute__((packed)) {
    uint16_t echoed_seq_num;        // Sequence number of the probe being acknowledged
    int8_t   rx_rssi_at_peer;       // RSSI of the received probe measured at the peer (dBm)
    float    peer_forward_pdr;      // Forward packet delivery ratio (d_f) computed at the peer
    uint16_t peer_bus_voltage_mv;   // Peer battery/bus voltage in millivolts
    int16_t  peer_current_ma;       // Peer current draw in milliamperes
} probe_ack_payload_t;

/**
 * @brief Wire-format packet structure exchanged over ESP-NOW
 */
typedef struct __attribute__((packed)) {
    uint8_t  magic;                         // Protocol validation byte (0xA5)
    uint8_t  type;                          // Packet type (mesh_pkt_type_t)
    uint16_t seq_num;                       // Monotonic sequence number
    uint32_t src_id;                        // Originating 32-bit Node ID
    uint32_t dst_id;                        // Destination 32-bit Node ID or MESH_BROADCAST_ID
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

/**
 * @brief Node connectivity status in the neighbor table
 */
typedef enum {
    NODE_STATUS_UNUSED  = 0,
    NODE_STATUS_ONLINE  = 1,
    NODE_STATUS_OFFLINE = 2
} node_status_t;

/**
 * @brief Neighbor node registry entry
 */
typedef struct {
    uint32_t      node_id;                  // 32-bit FNV-1a Node ID
    uint8_t       mac[6];                   // Physical 6-byte Wi-Fi STA MAC address
    int8_t        last_rssi;                // Last observed signal strength (dBm)
    int64_t       last_seen_ms;             // Timestamp in milliseconds of last valid packet
    uint32_t      rx_packets;               // Total valid packets received from this node
    node_status_t status;                   // ONLINE / OFFLINE / UNUSED
} node_entry_t;

/**
 * @brief Stage 4: Comprehensive bidirectional link quality metrics
 */
typedef struct {
    uint32_t peer_id;                       // 32-bit remote Node ID
    int8_t   last_rssi;                     // Most recently observed RSSI (dBm)
    float    avg_rssi;                      // EMA-smoothed RSSI (dBm)
    uint32_t probes_sent;                   // Probes transmitted to this peer
    uint32_t probe_acks_rx;                 // Valid probe acknowledgements received
    float    forward_pdr;                   // Forward Packet Delivery Ratio d_f [0.0 - 1.0]
    float    reverse_pdr;                   // Reverse Packet Delivery Ratio d_r [0.0 - 1.0]
    float    etx;                           // Expected Transmission Count: 1.0 / (d_f * d_r)
    uint32_t last_rtt_us;                   // Most recent round-trip time in microseconds
    float    avg_rtt_us;                    // Running average RTT in microseconds
    uint32_t min_rtt_us;                    // Minimum observed RTT in microseconds
    uint32_t max_rtt_us;                    // Maximum observed RTT in microseconds

    /* Stage 5: Sliding-window forward PDR tracking (last N expected packets from this peer) */
    uint16_t pdr_window[MESH_PDR_WINDOW_SIZE]; // ring buffer: 1 = received, 0 = missed
    uint8_t  pdr_window_head;                  // ring-buffer write index
    uint8_t  pdr_window_len;                   // valid entries in window (0 .. MESH_PDR_WINDOW_SIZE)
    uint16_t last_rx_seq;                      // last forward sequence number observed from this peer
    bool     pdr_seq_initialized;              // true once the first inbound packet was seen
    uint32_t pdr_last_eval_ms;                 // last time the window was advanced (rx or maintenance, ms)
} link_metrics_t;

/**
 * @brief Stage 4: INA219 power and battery telemetry readings
 */
typedef struct {
    bool  sensor_present;                   // true if INA219 was detected on the I2C bus
    float bus_voltage_v;                    // Voltage on load/battery side (Volts)
    float shunt_voltage_mv;                 // Voltage across 0.1 ohm shunt (millivolts)
    float current_ma;                       // Current flowing through shunt (milliamperes)
    float power_mw;                         // Power consumption (milliwatts)
} battery_telemetry_t;

#endif // MESH_TYPES_H

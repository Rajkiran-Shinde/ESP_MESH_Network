# Mesh Network V1.0 - API Documentation

This document provides a comprehensive reference of all project-level drivers, subsystems, and underlying ESP-IDF APIs used in the firmware.

---

## Table of Contents
1. [LED Driver Subsystem](#1-led-driver-subsystem)
2. [RF Antenna Switch Subsystem](#2-rf-antenna-switch-subsystem)
3. [Button Driver Subsystem (Interrupt & Debounce)](#3-button-driver-subsystem-interrupt--debounce)
4. [Wi-Fi Radio Subsystem](#4-wi-fi-radio-subsystem)
5. [ESP-NOW Radio Driver Subsystem](#5-esp-now-radio-driver-subsystem)
6. [Packet Protocol & Serialization Subsystem](#6-packet-protocol--serialization-subsystem)
7. [Node Identity & Table Subsystem (Stage 3)](#7-node-identity--table-subsystem-stage-3)
8. [NVS (Non-Volatile Storage) Subsystem](#8-nvs-non-volatile-storage-subsystem)

---

## 1. LED Driver Subsystem

* **Category:** Peripherals / Actuators
* **Tag:** `#LED` `#GPIO` `#Actuator`
* **Source Files:** [`include/led_driver.h`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/include/led_driver.h), [`src/drivers/led_driver.c`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/src/drivers/led_driver.c)

### Data Types

#### `led_id_t`
```c
typedef enum {
    LED_ID_0 = 0,  // D0 (GPIO 0)
    LED_ID_1 = 1   // D1 (GPIO 1)
} led_id_t;
```

### Functions
* `void led_driver_init(void)`: Configures GPIO pins for `LED_ID_0` and `LED_ID_1` as digital outputs with pull-up/down resistors disabled.
* `void led_set(led_id_t id, bool on)`: Sets designated LED state (Active-HIGH, 3.3V).
* `void led_toggle(led_id_t id)`: Inverts output state.

---

## 2. RF Antenna Switch Subsystem

* **Category:** Wireless / RF Front-End
* **Tag:** `#RF` `#Antenna` `#XIAO-ESP32C6` `#SPDT`
* **Source Files:** [`include/antenna_driver.h`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/include/antenna_driver.h), [`src/drivers/antenna_driver.c`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/src/drivers/antenna_driver.c)

### Functions
* `esp_err_t antenna_driver_init(mesh_antenna_t default_ant)`: Configures GPIO 3 (`PIN_RF_SWITCH_EN`) and GPIO 14 (`PIN_RF_ANT_SELECT`), activates RF switch IC, and routes default antenna path.
* `esp_err_t antenna_select(mesh_antenna_t ant)`: Selects between `ANTENNA_ONBOARD_PCB` and `ANTENNA_EXTERNAL_UFL`.
* `mesh_antenna_t antenna_get_active(void)`: Reads physical GPIO 14 state.

---

## 3. Button Driver Subsystem (Interrupt & Debounce)

* **Category:** Input / Human-Machine Interface
* **Tag:** `#Button` `#GPIO` `#ISR` `#Debounce` `#FreeRTOS`
* **Source Files:** [`include/button_driver.h`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/include/button_driver.h), [`src/drivers/button_driver.c`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/src/drivers/button_driver.c)

### Functions
* `esp_err_t button_driver_init(void)`: Sets `PIN_BTN` (D2 / GPIO 2) as active-LOW input with pull-up and negative-edge interrupt. Installs ISR service and allocates event queue.
* `bool button_wait_for_press(TickType_t ticks_to_wait)`: Blocks task on ISR queue, delays non-blockingly for 50 ms debounce (`MESH_BTN_DEBOUNCE_MS`), re-checks pin level, and returns `true` for a clean physical press.

---

## 4. Wi-Fi Radio Subsystem

* **Category:** Wireless Networking
* **Tag:** `#WiFi` `#PHY` `#STA` `#ChannelLock`
* **Source Files:** [`include/wifi_radio.h`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/include/wifi_radio.h), [`src/radio/wifi_radio.c`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/src/radio/wifi_radio.c)

### Functions
* `esp_err_t wifi_radio_init(uint8_t channel)`: Initializes NVS, network interface, default event loop, Station mode, sets storage to RAM, and locks channel to Channel 6.
* `esp_err_t wifi_radio_get_mac(uint8_t mac_out[6])`: Reads factory 6-byte Station MAC.

---

## 5. ESP-NOW Radio Driver Subsystem

* **Category:** Wireless Protocol
* **Tag:** `#ESPNOW` `#P2P` `#NonBlocking` `#FreeRTOS`
* **Source Files:** [`include/espnow_driver.h`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/include/espnow_driver.h), [`src/radio/espnow_driver.c`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/src/radio/espnow_driver.c)

### Functions
* `esp_err_t espnow_driver_init(void)`: Allocates RX queue (`s_rx_queue`), registers zero-log/zero-block callbacks, and adds broadcast peer (`FF:FF:FF:FF:FF:FF`).
* `esp_err_t espnow_driver_ensure_peer(const uint8_t mac[6])`: Checks peer table and dynamically registers peer MAC if absent.
* `esp_err_t espnow_driver_send(const uint8_t dst_mac[6], const mesh_packet_t *pkt)`: Transmits packet over ESP-NOW.
* `bool espnow_driver_receive(rx_queue_item_t *out_item, TickType_t ticks_to_wait)`: Blocks calling task on `s_rx_queue` until a validated packet arrives.

---

## 6. Packet Protocol & Serialization Subsystem

* **Category:** Protocol & Data Structures
* **Tag:** `#Packet` `#NodeID` `#SequenceNumber` `#ACK`
* **Source Files:** [`include/packet_protocol.h`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/include/packet_protocol.h), [`src/protocol/packet_protocol.c`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/src/protocol/packet_protocol.c)

### Data Types

#### `mesh_packet_t` (Packed Wire Format with 32-bit Node IDs)
```c
typedef struct __attribute__((packed)) {
    uint8_t  magic;                         // Protocol byte (0xA5)
    uint8_t  type;                          // Packet type (mesh_pkt_type_t)
    uint16_t seq_num;                       // Monotonic sequence number
    uint32_t src_id;                        // Originating 32-bit Node ID
    uint32_t dst_id;                        // Destination 32-bit Node ID or MESH_BROADCAST_ID
    uint8_t  payload_len;                   // Active payload byte count
    uint8_t  payload[MESH_MAX_PAYLOAD];     // Data payload
} mesh_packet_t;
```

### Functions
* `uint16_t packet_next_seq(void)`: Spinlock-protected monotonic sequence number generator.
* `esp_err_t packet_build(mesh_packet_t *pkt, mesh_pkt_type_t type, uint32_t dst_id, const void *payload, uint8_t payload_len)`: Assembles complete packet, auto-populating `src_id` from local node identity.
* `esp_err_t packet_build_ack(mesh_packet_t *pkt, uint32_t dst_id, uint16_t acked_seq)`: Encodes acknowledged sequence number in payload.
* `esp_err_t packet_build_cmd(mesh_packet_t *pkt, uint32_t dst_id, mesh_cmd_type_t cmd, uint8_t target_led)`: Builds actuator control command.
* `bool packet_validate(const uint8_t *data, int len, const mesh_packet_t **out_pkt)`: Validates magic byte, header size, bounds, and performs destination filtering (accepts `MESH_BROADCAST_ID` or local `Node ID`).
* `size_t packet_wire_len(const mesh_packet_t *pkt)`: Computes active wire length in bytes.

---

## 7. Node Identity & Table Subsystem (Stage 3)

* **Category:** Mesh Management / Identity
* **Tag:** `#Identity` `#FNV1a` `#NodeTable` `#Mutex` `#Heartbeat`
* **Source Files:** [`include/node_table.h`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/include/node_table.h), [`src/identity/node_table.c`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/src/identity/node_table.c)

### Data Types

#### `node_status_t`
```c
typedef enum {
    NODE_STATUS_UNUSED  = 0,
    NODE_STATUS_ONLINE  = 1,
    NODE_STATUS_OFFLINE = 2
} node_status_t;
```

#### `node_entry_t`
```c
typedef struct {
    uint32_t      node_id;                  // 32-bit FNV-1a Node ID
    uint8_t       mac[6];                   // Physical 6-byte Wi-Fi STA MAC address
    int8_t        last_rssi;                // Last observed signal strength (dBm)
    int64_t       last_seen_ms;             // Timestamp in milliseconds of last valid packet
    uint32_t      rx_packets;               // Total valid packets received from this node
    node_status_t status;                   // ONLINE / OFFLINE / UNUSED
} node_entry_t;
```

### Functions

#### `node_generate_id()`
* **Signature:** `uint32_t node_generate_id(const uint8_t mac[6])`
* **Description:** Computes a 32-bit FNV-1a hash over the 6-byte MAC address (`offset = 2166136261UL`, `prime = 16777619UL`). Ensures non-zero, non-broadcast result.

#### `node_table_init()`
* **Signature:** `esp_err_t node_table_init(const uint8_t local_mac[6])`
* **Description:** Creates the FreeRTOS synchronization mutex, computes local Node ID from MAC, and clears the table.

#### `node_table_upsert()`
* **Signature:** `esp_err_t node_table_upsert(uint32_t node_id, const uint8_t mac[6], int8_t rssi)`
* **Description:** Thread-safe dynamic neighbor registration:
  1. Checks for Self-Collision (`node_id == local_id && mac != local_mac`).
  2. Checks for Peer Collision (`node_id == existing_id && mac != existing_mac`).
  3. Updates timestamps, RSSI, and packet counters on existing nodes (transitions `OFFLINE` $\rightarrow$ `ONLINE`).
  4. Inserts new nodes into free slots or evicts the oldest `OFFLINE` node.
  5. Registers peer with ESP-NOW driver for unicast transmission.

#### `node_table_get_local_id()`
* **Signature:** `uint32_t node_table_get_local_id(void)`
* **Description:** Returns the local 32-bit Node ID.

#### `node_table_lookup_mac()`
* **Signature:** `bool node_table_lookup_mac(uint32_t node_id, uint8_t mac_out[6])`
* **Description:** Looks up the physical MAC address for a given Node ID.

#### `node_table_get_first_online()`
* **Signature:** `bool node_table_get_first_online(node_entry_t *out_entry)`
* **Description:** Finds the first currently active (`NODE_STATUS_ONLINE`) neighbor in the table.

#### `node_table_refresh_status()`
* **Signature:** `void node_table_refresh_status(void)`
* **Description:** Checks node inactivity against `MESH_NODE_TIMEOUT_MS` (10s) and transitions stale nodes to `NODE_STATUS_OFFLINE`.

#### `node_table_print_summary()`
* **Signature:** `void node_table_print_summary(void)`
* **Description:** Takes a thread-safe snapshot and outputs a formatted table showing Slot, Node ID, MAC, Status, RSSI, Age (ms), and Rx Packets.

---

## 8. NVS (Non-Volatile Storage) Subsystem

* **Category:** System Storage
* **Tag:** `#NVS` `#Flash` `#Calibration`
* **Header File:** `<nvs_flash.h>`

### `nvs_flash_init()`
Initializes default NVS partition with self-healing recovery if the partition was truncated or contains outdated version data.

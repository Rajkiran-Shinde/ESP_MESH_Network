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
7. [NVS (Non-Volatile Storage) Subsystem](#7-nvs-non-volatile-storage-subsystem)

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
Identifies which discrete LED is addressed.

---

### Functions

#### `led_driver_init()`
* **Signature:** `void led_driver_init(void)`
* **Description:** Configures GPIO pins for `LED_ID_0` (D0 / GPIO 0) and `LED_ID_1` (D1 / GPIO 1) as digital outputs with pull-up/down resistors disabled. Turns off both LEDs upon initialization.

#### `led_set()`
* **Signature:** `void led_set(led_id_t id, bool on)`
* **Description:** Sets the state of the designated LED.
* **Parameters:**
  * `id` (`led_id_t`): Target LED identifier (`LED_ID_0` or `LED_ID_1`).
  * `on` (`bool`): `true` to illuminate (Active-HIGH, 3.3V), `false` to turn off (0V).

#### `led_toggle()`
* **Signature:** `void led_toggle(led_id_t id)`
* **Description:** Reads the cached software state of the designated LED and inverts its output.

---

## 2. RF Antenna Switch Subsystem

* **Category:** Wireless / RF Front-End
* **Tag:** `#RF` `#Antenna` `#XIAO-ESP32C6` `#SPDT`
* **Source Files:** [`include/antenna_driver.h`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/include/antenna_driver.h), [`src/drivers/antenna_driver.c`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/src/drivers/antenna_driver.c)

### Data Types

#### `mesh_antenna_t`
```c
typedef enum {
    ANTENNA_ONBOARD_PCB  = 0,  // GPIO 3 = 0, GPIO 14 = 0 (Default ceramic chip antenna)
    ANTENNA_EXTERNAL_UFL = 1   // GPIO 3 = 0, GPIO 14 = 1 (External U.FL antenna connector)
} mesh_antenna_t;
```

---

### Functions

#### `antenna_driver_init()`
* **Signature:** `esp_err_t antenna_driver_init(mesh_antenna_t default_ant)`
* **Description:** Configures GPIO 3 (`PIN_RF_SWITCH_EN`) and GPIO 14 (`PIN_RF_ANT_SELECT`) with `GPIO_MODE_INPUT_OUTPUT`, powers ON the RF switch IC by pulling `PIN_RF_SWITCH_EN` LOW, and routes the RF path to the chosen default antenna.

#### `antenna_select()`
* **Signature:** `esp_err_t antenna_select(mesh_antenna_t ant)`
* **Description:** Switches the RF path dynamically between the onboard ceramic antenna and external U.FL connector.

#### `antenna_get_active()`
* **Signature:** `mesh_antenna_t antenna_get_active(void)`
* **Description:** Directly reads the hardware logic level on GPIO 14 to verify the current physical RF switch state.

---

## 3. Button Driver Subsystem (Interrupt & Debounce)

* **Category:** Input / Human-Machine Interface
* **Tag:** `#Button` `#GPIO` `#ISR` `#Debounce` `#FreeRTOS`
* **Source Files:** [`include/button_driver.h`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/include/button_driver.h), [`src/drivers/button_driver.c`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/src/drivers/button_driver.c)

### Functions

#### `button_driver_init()`
* **Signature:** `esp_err_t button_driver_init(void)`
* **Description:** Initializes `PIN_BTN` (D2 / GPIO 2) as an active-LOW input with internal pull-up and falling-edge interrupt (`GPIO_INTR_NEGEDGE`). Installs the GPIO ISR service and allocates the internal ISR notification queue.
* **Return Value:** `ESP_OK` on success.

#### `button_wait_for_press()`
* **Signature:** `bool button_wait_for_press(TickType_t ticks_to_wait)`
* **Description:** Blocks the calling FreeRTOS task on the internal ISR queue. When an interrupt arrives, it performs a non-blocking software debounce delay (`MESH_BTN_DEBOUNCE_MS`), re-checks the pin level, flushes contact chatter, and returns `true` for a verified physical press.
* **Parameters:**
  * `ticks_to_wait`: Maximum ticks to wait (e.g., `portMAX_DELAY`).
* **Return Value:** `true` if a verified press occurred; `false` on timeout.

---

## 4. Wi-Fi Radio Subsystem

* **Category:** Wireless Networking
* **Tag:** `#WiFi` `#PHY` `#STA` `#ChannelLock`
* **Source Files:** [`include/wifi_radio.h`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/include/wifi_radio.h), [`src/radio/wifi_radio.c`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/src/radio/wifi_radio.c)

### Functions

#### `wifi_radio_init()`
* **Signature:** `esp_err_t wifi_radio_init(uint8_t channel)`
* **Description:** Initializes NVS storage, network interface, default event loop, starts the Wi-Fi driver in Station mode (`WIFI_MODE_STA`), sets storage to `WIFI_STORAGE_RAM` (preventing Flash wear), and locks the radio onto the specified channel.
* **Parameters:**
  * `channel`: Wi-Fi 2.4GHz primary channel (e.g., `MESH_WIFI_CHANNEL` = 6).
* **Return Value:** `ESP_OK` on success.

#### `wifi_radio_get_mac()`
* **Signature:** `esp_err_t wifi_radio_get_mac(uint8_t mac_out[6])`
* **Description:** Reads the factory pre-programmed 6-byte Station MAC address.
* **Parameters:**
  * `mac_out`: 6-byte output buffer.

---

## 5. ESP-NOW Radio Driver Subsystem

* **Category:** Wireless Protocol
* **Tag:** `#ESPNOW` `#P2P` `#NonBlocking` `#FreeRTOS`
* **Source Files:** [`include/espnow_driver.h`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/include/espnow_driver.h), [`src/radio/espnow_driver.c`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/src/radio/espnow_driver.c)

### Functions

#### `espnow_driver_init()`
* **Signature:** `esp_err_t espnow_driver_init(void)`
* **Description:** Allocates the FreeRTOS RX queue (`s_rx_queue`), initializes the ESP-NOW stack, registers the receive callback (`espnow_recv_cb`) and send callback (`espnow_send_cb`), and registers the universal broadcast peer (`FF:FF:FF:FF:FF:FF`).
* **Return Value:** `ESP_OK` on success.

#### `espnow_driver_ensure_peer()`
* **Signature:** `esp_err_t espnow_driver_ensure_peer(const uint8_t mac[6])`
* **Description:** Verifies whether a peer MAC is registered in the ESP-NOW peer table and dynamically adds it if absent.
* **Parameters:**
  * `mac`: 6-byte target peer MAC.

#### `espnow_driver_send()`
* **Signature:** `esp_err_t espnow_driver_send(const uint8_t dst_mac[6], const mesh_packet_t *pkt)`
* **Description:** Ensures peer registration and transmits a mesh packet over the air via `esp_now_send()`.
* **Parameters:**
  * `dst_mac`: Target unicast MAC or broadcast address.
  * `pkt`: Pointer to the packet structure to transmit.

#### `espnow_driver_receive()`
* **Signature:** `bool espnow_driver_receive(rx_queue_item_t *out_item, TickType_t ticks_to_wait)`
* **Description:** Non-polling task blocking function. Dequeues the next received packet from `s_rx_queue`.
* **Parameters:**
  * `out_item`: Buffer to store the dequeued packet, sender MAC, and RSSI.
  * `ticks_to_wait`: Maximum wait ticks (`portMAX_DELAY`).
* **Return Value:** `true` if an item was received; `false` on timeout.

---

## 6. Packet Protocol & Serialization Subsystem

* **Category:** Protocol & Data Structures
* **Tag:** `#Packet` `#Framing` `#SequenceNumber` `#ACK`
* **Source Files:** [`include/packet_protocol.h`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/include/packet_protocol.h), [`src/protocol/packet_protocol.c`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/src/protocol/packet_protocol.c)

### Key Types

#### `mesh_pkt_type_t`
```c
typedef enum {
    PKT_TYPE_HELLO = 0x01,  // Beacon discovery
    PKT_TYPE_DATA  = 0x02,  // Application data
    PKT_TYPE_ACK   = 0x03,  // Explicit acknowledgement
    PKT_TYPE_CMD   = 0x04   // Remote command execution
} mesh_pkt_type_t;
```

#### `mesh_packet_t` (Packed Wire Format)
```c
typedef struct __attribute__((packed)) {
    uint8_t  magic;                         // Protocol byte (0xA5)
    uint8_t  type;                          // Packet type
    uint16_t seq_num;                       // Monotonic sequence number
    uint8_t  src_mac[6];                    // Transmitting MAC
    uint8_t  dst_mac[6];                    // Target MAC
    uint8_t  payload_len;                   // Active payload byte count
    uint8_t  payload[MESH_MAX_PAYLOAD];     // Data payload
} mesh_packet_t;
```

---

### Functions

#### `packet_next_seq()`
* **Signature:** `uint16_t packet_next_seq(void)`
* **Description:** Thread-safe generator for monotonic sequence numbers protected by a FreeRTOS critical section.

#### `packet_build()`
* **Signature:** `esp_err_t packet_build(mesh_packet_t *pkt, mesh_pkt_type_t type, const uint8_t dst_mac[6], const void *payload, uint8_t payload_len)`
* **Description:** Constructs a complete mesh packet with magic byte, sequence number, source/destination MAC, and payload.

#### `packet_build_ack()`
* **Signature:** `esp_err_t packet_build_ack(mesh_packet_t *pkt, const uint8_t dst_mac[6], uint16_t acked_seq)`
* **Description:** Builds an explicit ACK packet carrying the acknowledged sequence number in its payload.

#### `packet_build_cmd()`
* **Signature:** `esp_err_t packet_build_cmd(mesh_packet_t *pkt, const uint8_t dst_mac[6], mesh_cmd_type_t cmd, uint8_t target_led)`
* **Description:** Builds a remote actuator command packet (e.g. `CMD_TOGGLE_LED`).

#### `packet_validate()`
* **Signature:** `bool packet_validate(const uint8_t *data, int len, const mesh_packet_t **out_pkt)`
* **Description:** Validates raw bytes against magic byte, minimum header size, and payload bounds.

#### `packet_wire_len()`
* **Signature:** `size_t packet_wire_len(const mesh_packet_t *pkt)`
* **Description:** Computes the exact number of bytes to transmit over ESP-NOW.

---

## 7. NVS (Non-Volatile Storage) Subsystem

* **Category:** System Storage
* **Tag:** `#NVS` `#Flash` `#Calibration`
* **Header File:** `<nvs_flash.h>`

### `nvs_flash_init()`
Initializes default NVS partition with self-healing recovery if the partition was truncated or contains outdated version data.

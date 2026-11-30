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
8. [Link Quality & ETX Monitoring Subsystem (Stage 4/5)](#8-link-quality--etx-monitoring-subsystem-stage-45)
9. [NVS (Non-Volatile Storage) Subsystem](#9-nvs-non-volatile-storage-subsystem)
10. [Deep Sleep Wake Subsystem (Stage 5)](#10-deep-sleep-wake-subsystem-stage-5)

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
    LED_ID_1 = 1   // D1 (GPIO 1) - Onboard BLUE user LED (remote CMD_TOGGLE_BLUE_LED target)
} led_id_t;
```

### Functions
* `void led_driver_init(void)`: Configures GPIO pins for `LED_ID_0` (D0 / GPIO 0, Green status LED) and `LED_ID_1` (D1 / GPIO 1, onboard BLUE user LED) as digital outputs with pull-up/down resistors disabled. Both start OFF.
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
* `typedef enum { BUTTON_EVENT_SHORT_PRESS = 0, BUTTON_EVENT_LONG_HOLD = 1 } button_event_t`: Classifies a press as short (released before threshold) or long hold (held >= `MESH_BTN_LONG_HOLD_MS` = 2000 ms).
* `bool button_wait_for_event(TickType_t ticks_to_wait, button_event_t *out_event)`: Waits for a debounced press, then classifies it by measuring hold duration. Yields to other FreeRTOS tasks while polling (never busy-loops). Waits for release before returning.
* `bool button_verify_hold(uint32_t hold_ms)`: Verifies D2 is held active-LOW for the full `hold_ms` duration. Used after a GPIO wakeup from Deep Sleep to confirm an intentional wake.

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

#### Command types (`mesh_cmd_type_t`)
* `CMD_TOGGLE_LED = 0x01`: Toggle state of target LED (`target_led`: 0 = `LED_ID_0`, 1 = `LED_ID_1`).
* `CMD_TOGGLE_BLUE_LED = 0x02`: Toggle onboard BLUE LED (`LED_ID_1` / D1); carried inside `PKT_TYPE_PROBE` packets via `probe_payload_t.probe_cmd` (Stage 5).

#### Probe payload (`probe_payload_t`)
```c
typedef struct __attribute__((packed)) {
    uint32_t probe_batch_id;    // Unique burst sequence/session identifier
    uint16_t probe_idx;         // Current probe index (1..probe_total)
    uint16_t probe_total;       // Total probes in this measurement burst
    uint16_t bus_voltage_mv;    // Local battery/bus voltage in millivolts
    int16_t  current_ma;        // Local current draw in milliamperes
    uint8_t  probe_cmd;         // mesh_cmd_type_t carried inside the probe (0 = none, CMD_TOGGLE_BLUE_LED)
} probe_payload_t;
```

### Functions
* `uint16_t packet_next_seq(void)`: Spinlock-protected monotonic sequence number generator.
* `esp_err_t packet_build(mesh_packet_t *pkt, mesh_pkt_type_t type, uint32_t dst_id, const void *payload, uint8_t payload_len)`: Assembles complete packet, auto-populating `src_id` from local node identity.
* `esp_err_t packet_build_ack(mesh_packet_t *pkt, uint32_t dst_id, uint16_t acked_seq)`: Encodes acknowledged sequence number in payload.
* `esp_err_t packet_build_cmd(mesh_packet_t *pkt, uint32_t dst_id, mesh_cmd_type_t cmd, uint8_t target_led)`: Builds actuator control command.
* `esp_err_t packet_build_probe(mesh_packet_t *pkt, uint32_t dst_id, const probe_payload_t *probe_data)`: Builds a link measurement probe packet; `probe_data->probe_cmd` may carry `CMD_TOGGLE_BLUE_LED`.
* `esp_err_t packet_build_probe_ack(mesh_packet_t *pkt, uint32_t dst_id, const probe_ack_payload_t *ack_data)`: Builds a link measurement probe response packet.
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
* **Description:** Checks node inactivity against `MESH_NODE_TIMEOUT_MS` (10s) and transitions stale nodes to `NODE_STATUS_OFFLINE`. On each ONLINE -> OFFLINE transition, the peer's link metrics are invalidated immediately (`link_metrics_invalidate_peer()`) under the same mutex protection cycle.

#### `node_table_print_summary()`
* **Signature:** `void node_table_print_summary(void)`
* **Description:** Takes a thread-safe snapshot and outputs a formatted table showing Slot, Node ID, MAC, Status, RSSI, Age (ms), Rx Packets, PDR_F, PDR_R, ETX and RTT AVG. OFFLINE nodes display `0.0%` PDR and `INF`/`---` for ETX and RTT instead of stale pre-disconnect values.

---

## 8. Link Quality & ETX Monitoring Subsystem (Stage 4/5)

* **Category:** Monitoring / Link Quality
* **Tag:** `#PDR` `#ETX` `#RTT` `#LinkMetrics` `#Mutex` `#FreeRTOS`
* **Source Files:** [`include/link_metrics.h`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/include/link_metrics.h), [`src/monitoring/link_metrics.c`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/src/monitoring/link_metrics.c)

### Overview

The link metrics subsystem tracks per-peer bidirectional link quality: Forward PDR (`d_f`), Reverse PDR (`d_r`), Expected Transmission Count (`ETX = 1.0 / (d_f * d_r)`), RSSI (EMA-smoothed), and RTT statistics. All shared state is protected by a single FreeRTOS mutex (`xSemaphoreCreateMutex` / `xSemaphoreTake` / `xSemaphoreGive`) and follows the lock ordering **node table -> link metrics** (never inverted) to remain deadlock-free.

### Data Types

#### `link_metrics_t` (in `include/mesh_types.h`)
```c
typedef struct {
    uint32_t      peer_id;         // 32-bit remote Node ID
    int8_t        last_rssi;       // Most recently observed RSSI (dBm)
    float         avg_rssi;        // EMA-smoothed RSSI (dBm)
    uint32_t      probes_sent;     // Probes transmitted to this peer
    uint32_t      probe_acks_rx;   // Valid probe acknowledgements received
    float         forward_pdr;     // Forward Packet Delivery Ratio d_f [0.0 - 1.0]
    float         reverse_pdr;     // Reverse Packet Delivery Ratio d_r [0.0 - 1.0]
    float         etx;             // Expected Transmission Count: 1.0 / (d_f * d_r)
    uint32_t      last_rtt_us;     // Most recent round-trip time in microseconds
    float         avg_rtt_us;      // Running average RTT in microseconds
    uint32_t      min_rtt_us;      // Minimum observed RTT in microseconds
    uint32_t      max_rtt_us;      // Maximum observed RTT in microseconds
    /* Sliding-window forward PDR tracking (last MESH_PDR_WINDOW_SIZE expected packets) */
    uint16_t      pdr_window[MESH_PDR_WINDOW_SIZE];
    uint8_t       pdr_window_head;
    uint8_t       pdr_window_len;
    uint16_t      last_rx_seq;
    bool          pdr_seq_initialized;
    uint32_t      pdr_last_eval_ms;
} link_metrics_t;
```

### Configuration (`include/config.h`)

| Macro | Value | Meaning |
| :--- | :--- | :--- |
| `MESH_PDR_WINDOW_SIZE` | 20 | Sliding-window depth: last N expected packets per peer used for PDR_F |
| `MESH_HELLO_INTERVAL_MS` | 3000 | Expected beacon interval; silence beyond this is counted as missed intervals |
| `MESH_ETX_MAX` | 99.9f | ETX clamp for very lossy (but alive) links |
| `MESH_ETX_INF` | 99.99f | ETX sentinel when the link is dead (either PDR approaches 0) |

### Functions

* `esp_err_t link_metrics_init(void)`: Creates the FreeRTOS mutex and clears the tracking table.
* `void link_metrics_record_rx_rssi(uint32_t peer_id, int8_t rssi)`: Updates instantaneous and EMA-smoothed RSSI for a peer.
* `void link_metrics_record_probe_tx(uint32_t peer_id, uint16_t seq_num)`: Records an outgoing probe timestamp for RTT measurement.
* `float link_metrics_on_probe_rx(uint32_t sender_id, uint16_t seq_num, int8_t rssi)`: Processes an incoming probe, records its sequence in the sliding forward-PDR window, and returns the current PDR_F.
* `void link_metrics_on_probe_ack_rx(uint32_t peer_id, const probe_ack_payload_t *ack_data, int8_t local_rx_rssi)`: Completes RTT measurement, updates forward/reverse PDR, and recalculates bidirectional ETX.
* `void link_metrics_reset_peer(uint32_t peer_id)`: Clears a peer's probe statistics and sliding window before a fresh measurement run.
* **`void link_metrics_record_rx_seq(uint32_t peer_id, uint16_t seq_num)` (NEW):** Records any valid inbound packet (HELLO/DATA/CMD/ACK) into the peer's sliding forward-PDR window: 1 received entry plus `(gap - 1)` missed entries where `gap = (uint16_t)(rx_seq - last_rx_seq)`. Recomputes PDR_F and ETX.
* **`void link_metrics_maintenance(void)` (NEW):** Called from the housekeeping timer every `MESH_STATUS_CHECK_MS`. For peers silent longer than `MESH_HELLO_INTERVAL_MS`, missed beacon intervals are shifted into the sliding window as losses (0) so PDR_F decays smoothly toward 0.0% instead of freezing at 100.0%.
* **`void link_metrics_invalidate_peer(uint32_t peer_id)` (NEW):** Called when a node transitions to OFFLINE: PDR_F = 0.0f, PDR_R = 0.0f, ETX = `MESH_ETX_INF`, RTT stats = 0, sliding window and sequence state cleared. Recovery starts from fresh packets only.
* `bool link_metrics_get(uint32_t peer_id, link_metrics_t *out_metrics)`: Thread-safe copy of current metrics for a peer.
* `void link_metrics_print_report(void)`: Formatted console report of PDR_F, PDR_R, ETX and RTT per peer (dead links print `INF` for ETX and `---` for RTT).

### PDR_F sliding-window mechanics

Every inbound packet from a peer advances that peer's 20-entry ring window:
* In-order packet (`gap == 1`): push `1` (received).
* Lost packet(s) (`gap > 1`): push `gap - 1` zeros (missed), then `1` for the received packet.
* Duplicate (`gap == 0`): ignored.

PDR_F = (received entries) / (total window entries). The housekeeping maintenance timer additionally pushes zeros for every full beacon interval of silence, so a peer that stops transmitting is not stuck at 100.0% — PDR_F decays toward 0.0% and ETX climbs to `MESH_ETX_INF`.

### Offline invalidation

When `node_table_refresh_status()` moves a peer to `NODE_STATUS_OFFLINE` (AGE > `MESH_NODE_TIMEOUT_MS`), `link_metrics_invalidate_peer()` is invoked under the node-table mutex, immediately zeroing PDR_F/PDR_R, setting ETX to `MESH_ETX_INF`, clearing RTT statistics and the sliding window. The serial printers then show `0.0%` PDR and `INF`/`---` for ETX/RTT for OFFLINE nodes. A returning node re-enters as ONLINE on its next packet and rebuilds metrics from fresh packets only — a single stray beacon never resurrects stale pre-disconnect numbers.

### `nvs_flash_init()`
Initializes default NVS partition with self-healing recovery if the partition was truncated or contains outdated version data.

---

## 9. NVS (Non-Volatile Storage) Subsystem

* **Category:** System Storage
* **Tag:** `#NVS` `#Flash` `#Calibration`
* **Header File:** `<nvs_flash.h>`

### `nvs_flash_init()`
Initializes default NVS partition with self-healing recovery if the partition was truncated or contains outdated version data.

---

## 10. Deep Sleep Wake Subsystem (Stage 5)

* **Category:** Power Management / System
* **Tag:** `#DeepSleep` `#Wakeup` `#GPIO` `#Power` `#ESP-IDF`
* **Source Files:** [`include/button_driver.h`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/include/button_driver.h), [`src/drivers/button_driver.c`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/src/drivers/button_driver.c), [`include/led_driver.h`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/include/led_driver.h), [`src/drivers/led_driver.c`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/src/drivers/led_driver.c), [`src/main.c`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/src/main.c), [`include/config.h`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/include/config.h)

### Overview

Stage 5 adds Deep Sleep support: a node can enter ultra-low-power Deep Sleep and wake on a GPIO button press. D2 / GPIO 2 (`PIN_BTN`) serves a dual purpose — a **short press** triggers the normal probe burst, while a **2000 ms press-and-hold** enters Deep Sleep. On wake, the node requires the button to be held for the full 2000 ms before entering Active mode; accidental taps return to Deep Sleep.

### Configuration (`include/config.h`)

| Macro | Value | Meaning |
| :--- | :--- | :--- |
| `MESH_BTN_LONG_HOLD_MS` | 2000 | Press-and-hold threshold (ms) to enter Deep Sleep |
| `MESH_BTN_DEBOUNCE_MS` | 50 | Software debounce for press and release edges |

### Pin Mapping

| Board Pin | GPIO | Function | Notes |
| :--- | :--- | :--- | :--- |
| **D0** | `GPIO_NUM_0` | Green status LED | Driven LOW and `gpio_hold_en` during Deep Sleep; `gpio_hold_dis` on wake |
| **D2** | `GPIO_NUM_2` | Button + Deep Sleep wake | Active-LOW; short press = probe burst, 2000 ms hold = enter Deep Sleep, GPIO wakeup source |
| **D1** | `GPIO_NUM_1` | BLUE LED | Beacon heartbeat moved here (was D0); also `CMD_TOGGLE_BLUE_LED` target |

### State Machine

```
ACTIVE MODE
   |
   | User presses D2 for 2000 ms (long hold)
   v
Entering Deep Sleep
   | esp_now_deinit(), esp_wifi_stop()
   | led_fast_blink(GREEN, 6, 50ms)
   | gpio_hold_en(GREEN / D0)
   | esp_deep_sleep_enable_gpio_wakeup(D2, LOW)
   | esp_deep_sleep_start()
   v
DEEP SLEEP (uA power draw)
   |
   | GPIO wakeup on D2 (LOW)
   v
app_main() starts -> esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_GPIO
   |
   | button_verify_hold(2000 ms) ?
   | No (released early) -----> Re-arm wake, return to Deep Sleep
   | Yes
   v
gpio_hold_dis(GREEN / D0)
   | led_fast_blink(GREEN, 6, 50ms)
   | Wait for button release
   v
Normal mesh initialization (Wi-Fi, ESP-NOW, tasks)
   v
ACTIVE MODE
```

### Functions

* **`button_event_t`**: `BUTTON_EVENT_SHORT_PRESS` (0) or `BUTTON_EVENT_LONG_HOLD` (1).
* **`button_wait_for_event(ticks_to_wait, &out_event)`**: Waits for a debounced press on D2, then measures hold duration. Reports `LONG_HOLD` if held >= `MESH_BTN_LONG_HOLD_MS`, else `SHORT_PRESS`. Yields to other FreeRTOS tasks while polling (never busy-loops). Waits for release before returning.
* **`button_verify_hold(hold_ms)`**: Verifies D2 is held active-LOW for the full duration. Returns `false` if released early (accidental tap). Used in `app_main()` after a GPIO wakeup.
* **`led_fast_blink(id, cycles, interval_ms)`**: Fast-blinks an LED for `cycles` repetitions of `interval_ms` ms ON + `interval_ms` ms OFF. Used for Deep Sleep entry/exit visual indication.
* **`esp_deep_sleep_enable_gpio_wakeup(BIT(PIN_BTN), ESP_GPIO_WAKEUP_GPIO_LOW)`**: Enables D2 as a Deep Sleep wakeup source (active-LOW).
* **`gpio_hold_en(PIN_LED_0)` / `gpio_hold_dis(PIN_LED_0)`**: Holds D0 low during Deep Sleep; releases on wake before `led_driver_init()` reconfigures it.
* **`esp_deep_sleep_start()`**: Enters Deep Sleep. Never returns — the chip resets and `app_main()` restarts on wake.

### Button Dual-Purpose Behavior

| Press Duration | Action |
| :--- | :--- |
| Short press (< 2000 ms) | Normal probe burst (20 probes, probe #1 carries `CMD_TOGGLE_BLUE_LED`) |
| Long hold (>= 2000 ms) | Enter Deep Sleep |

### Wake Confirmation

On every Deep Sleep wake, `app_main()` checks `esp_sleep_get_wakeup_cause()`. If `ESP_SLEEP_WAKEUP_GPIO`, it calls `button_verify_hold(MESH_BTN_LONG_HOLD_MS)`:
* **Hold confirmed**: Release GPIO hold on D0, fast-blink Green LED, wait for button release, continue normal mesh initialization.
* **Released early**: Re-arm GPIO wakeup on D2 and immediately return to `esp_deep_sleep_start()` — prevents accidental taps from waking the node.

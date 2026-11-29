# Stage 3: Node Identity, Dynamic Discovery & Health Tracking

## 1. Welcome to Stage 3: Who's in the Room? 🆔

In **Stage 2**, two nodes established a direct line of communication using ESP-NOW. But as our network grows to 3, 4, or more nodes, raw 6-byte MAC addresses like `84:FC:E6:9D:41:A0` become cumbersome to work with and bloat packet headers.

In **Stage 3 ("Node Identity")**, we upgrade the network with:
- **32-Bit Numerical Node IDs**: Derived deterministically from each board's hardware MAC address using the **FNV-1a** hashing algorithm (e.g. `0x8A3F12C4`).
- **Dynamic Multi-Node Table**: Automatically discovers up to 10 neighboring nodes without hardcoded MAC lists.
- **Live Health Tracking (Heartbeat & Status)**: Tracks whether each neighbor is **ONLINE** or **OFFLINE** based on a 10-second activity window.
- **Duplicate Node ID & Conflict Protection**: Detects and rejects hash collisions or spoofed IDs.
- **Mutex-Protected Thread Safety**: Uses FreeRTOS mutexes (`xSemaphoreCreateMutex()`) so multiple tasks can query and update the table without memory corruption.

---

## 2. How Node IDs Work (The Digital Fingerprint) 🔍

Every ESP32-C6 has a globally unique 48-bit factory MAC address burned into its eFuse hardware.

Instead of transmitting bulky 6-byte MAC addresses in every mesh header, we convert the 6 bytes into a compact 4-byte (`uint32_t`) number using the **FNV-1a (Fowler–Noll–Vo)** hash:

```text
Local MAC: 84 : FC : E6 : 1A : 2B : 3C
              ↓ (FNV-1a Hash)
Local Node ID: 0x8A3F12C4
```

### Safety Guarantees:
- **No Sentinels**: If the hash produces `0x00000000` (`MESH_INVALID_ID`) or `0xFFFFFFFF` (`MESH_BROADCAST_ID`), it is XORed with `0x1` to guarantee uniqueness.
- **Deterministic**: A board will always calculate the exact same Node ID every time it powers on.

---

## 3. Node Table & Housekeeping (How It Works)

```mermaid
flowchart TD
    subgraph RX ["Packet Reception"]
        IN_PKT["Incoming Packet (src_id, MAC, RSSI)"] --> UPSERT["node_table_upsert()"]
    end

    subgraph Table ["Mutex-Protected Node Table"]
        UPSERT --> DUP_CHECK{"Duplicate ID?"}
        DUP_CHECK -->|Collision| REJECT["Reject & Log Warning"]
        DUP_CHECK -->|Valid| MATCH{"Known Node?"}
        MATCH -->|Yes| UPDATE["Update RSSI & Timestamp\nSet ONLINE"]
        MATCH -->|No| INSERT["Insert into Free Slot\nCall espnow_driver_ensure_peer()"]
    end

    subgraph Housekeeping ["Periodic Housekeeping Task (2s)"]
        TIMER["Every 2 Seconds"] --> REFRESH["node_table_refresh_status()"]
        REFRESH --> TIMEOUT{"Last seen > 10s?"}
        TIMEOUT -->|Yes| MARK_OFF["Mark OFFLINE"]
        TIMEOUT -->|No| KEEP_ON["Keep ONLINE"]
        TIMER -->|Every 6s| PRINT["node_table_print_summary()"]
    end
```

### 1. Dynamic Upsert (`node_table_upsert`)
Whenever **any** packet (`HELLO`, `CMD`, `DATA`, `ACK`) arrives:
1. **Self-Collision Check**: If an incoming packet claims our own local Node ID but comes from a different MAC, it is flagged as a conflict.
2. **Peer-Collision Check**: If an incoming packet uses an existing Node ID but has a different MAC address, it is rejected.
3. **Activity Tracking**: Updates the node's `last_rssi`, packet counter, and timestamps `last_seen_ms`.
4. **Reconnection**: If an `OFFLINE` node sends a packet, it automatically transitions back to `ONLINE`!

### 2. Housekeeping Task (`housekeeping_task`)
Runs every 2 seconds (`MESH_STATUS_CHECK_MS`):
- Checks all entries: if `(now - last_seen_ms) > 10,000 ms`, the node is marked **OFFLINE**.
- Every ~6 seconds, it prints a clean console dashboard.

---

## 4. Live Console Summary (What You See)

Here is what the live node table output looks like in the Serial Monitor (115200 baud):

```text
==========================================================================================
                                MESHNET NODE TABLE SUMMARY                                
 Local Node: 0x8A3F12C4 | MAC: 84:FC:E6:11:22:33 | Table Limit: 10 nodes
------------------------------------------------------------------------------------------
 SLOT |  NODE ID   |        MAC        |  STATUS | RSSI (dBm) | AGE (ms) | RX PACKETS 
------------------------------------------------------------------------------------------
  00  | 0x4B2C89A1 | 84:FC:E6:AA:BB:CC | ONLINE  |    -42     |     450  |         18
  01  | 0x9F10DE34 | 84:FC:E6:DD:EE:FF | OFFLINE |    -78     |   12400  |          4
------------------------------------------------------------------------------------------
 Summary: 2 Active Node(s) (1 Online, 1 Offline)
==========================================================================================
```

---

## 5. Wireless Button Control with Node IDs

In Stage 3, when you press the tactile button on **D2**:
1. `button_task` calls `node_table_get_first_online(&peer)`.
2. If an active neighbor is found, it sends a unicast `PKT_TYPE_CMD` addressed to that specific `peer.node_id`.
3. If no neighbor is online yet, it falls back to broadcasting to `MESH_BROADCAST_ID`.
4. The receiver validates that the packet is addressed to its local ID, toggles its LED, and returns an `ACK` addressed to the sender's `src_id`!

---

## 6. Build Metrics

| Metric | Utilized | Capacity | Percentage |
| :--- | :--- | :--- | :--- |
| **RAM (Internal SRAM)** | 36,676 Bytes | 327,680 Bytes | **11.2%** |
| **Flash Memory** | 841,926 Bytes | 1,048,576 Bytes (App partition) | **80.3%** |
| **Neighbor Capacity** | 10 Concurrent Nodes | Configurable via `MESH_MAX_NODES` | |
| **Synchronization** | FreeRTOS Mutex (`xSemaphoreCreateMutex`) | Zero Busy-Waits | |

Stage 3 Node Identity is fully built, tested, and verified on ESP32-C6! 🚀

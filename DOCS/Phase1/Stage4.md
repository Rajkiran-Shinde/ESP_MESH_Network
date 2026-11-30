# Stage 4: Forward PDR Fix, Offline Metrics Invalidation & Probe Blue LED Toggle

## 1. Welcome to Stage 4: Making the Measurements Honest 📏

In **Stage 3**, the mesh network learned node identities (FNV-1a 32-bit IDs), dynamic neighbor discovery, and ONLINE/OFFLINE health tracking with a 10-second activity window. The Stage 4 measurement system (probes, RTT, PDR, ETX, INA219 telemetry) was already in place, but two bugs and one gap remained:

1. **`PDR_F` was stuck at 100.0%** even during heavy packet loss or total peer silence — it only ever counted received packets and never accounted for missed sequence numbers.
2. **Stale link metrics survived disconnects** — when a neighbor timed out and flipped to `OFFLINE`, the metrics report kept displaying its last `PDR_F`, `PDR_R`, `ETX` and `RTT AVG` as if the link were still healthy.
3. **No remote onboard-LED control from probes** — the button could toggle a remote LED via `PKT_TYPE_CMD`, but the probe/measurement path had no way to carry a toggle command, and there was no onboard BLUE LED abstraction.

This stage fixes all three, cleanly following the existing modular architecture, FreeRTOS mutex synchronization, and documentation style of Stage 1-3.

---

## 2. What Changed (3 Updates)

| # | Area | Files | Summary |
|---|------|-------|---------|
| 1 | Forward PDR calculation | `include/link_metrics.h`, `src/monitoring/link_metrics.c`, `include/mesh_types.h`, `include/config.h`, `src/main.c` | Per-peer sliding sequence window (last 20 expected packets); gap-based missed-packet accounting on every inbound packet; periodic silence decay in the housekeeping timer; ETX recalculated as `1.0 / (PDR_F * PDR_R)` with `MESH_ETX_INF` sentinel |
| 2 | Stale metrics on OFFLINE | `src/identity/node_table.c`, `include/link_metrics.h`, `src/monitoring/link_metrics.c` | Immediate metrics invalidation (PDR = 0.0%, ETX = `MESH_ETX_INF`, RTT cleared, window cleared) under mutex when a node transitions to OFFLINE; serial printers show `0.0%` / `INF` / `---` for offline nodes |
| 3 | Probe + remote BLUE LED toggle | `include/mesh_types.h`, `include/packet_protocol.h`, `src/main.c` | `CMD_TOGGLE_BLUE_LED` command carried inside `PKT_TYPE_PROBE` via `probe_cmd`; onboard BLUE LED is `LED_ID_1` (D1 / GPIO 1); button burst sends probe #1 with the toggle flag; receiver toggles BLUE LED and still ACKs for RTT/PDR |

---

## 3. Update 1: Forward PDR (`PDR_F`) No Longer Frozen at 100.0%

### The bug

`link_metrics_on_probe_rx()` tracked arrivals with `rx_count / highest_idx` where both counters advanced together on every received probe — so `PDR_F` stayed pinned at `100.0%` even when the peer stopped transmitting or packets were lost.

### The fix — sliding sequence window (`link_metrics.c`)

Each peer's `link_metrics_t` now carries a 20-entry ring window (`MESH_PDR_WINDOW_SIZE`, configurable in `config.h`):

```c
uint16_t pdr_window[MESH_PDR_WINDOW_SIZE]; // 1 = received, 0 = missed
uint8_t  pdr_window_head;
uint8_t  pdr_window_len;
uint16_t last_rx_seq;
bool     pdr_seq_initialized;
uint32_t pdr_last_eval_ms;
```

On every valid inbound packet (HELLO/DATA/CMD/ACK — handled in `main.c` via `link_metrics_record_rx_seq()`; probes via `link_metrics_on_probe_rx()`):

1. Compute the sequence gap: `gap = (uint16_t)(rx_seq - last_rx_seq)` (wraparound-safe).
2. `gap == 0` → duplicate/retransmission, ignored.
3. `gap >= 1` → push `gap - 1` zeros (missed packets), then push `1` (this received packet).
4. First packet from a peer seeds the window with a single `1`.

`PDR_F = (received entries) / (total window entries)` is recomputed after every update, and ETX is refreshed immediately afterward.

### The fix — silence decay (`link_metrics_maintenance()`)

If a peer goes silent, no new packets arrive to push zeros, so the window would freeze. The existing housekeeping/aging timer (runs every `MESH_STATUS_CHECK_MS = 2000 ms`) now calls `link_metrics_maintenance()`:

* For each tracked peer, measure `silence_ms = now - pdr_last_eval_ms`.
* If `silence_ms > MESH_HELLO_INTERVAL_MS` (3000 ms, the expected beacon interval), push `silence_ms / MESH_HELLO_INTERVAL_MS` zeros into the window (capped at window size), advance `pdr_last_eval_ms`, and recompute `PDR_F` + `ETX`.

Result: a silent peer's `PDR_F` decays smoothly toward `0.0%` (window fully overwritten with zeros after ~20 missed beacons) instead of freezing at `100.0%`.

### ETX recalculation

`ETX = 1.0f / (PDR_F * PDR_R)`, computed by the new `link_metrics_recalc_etx()` helper and invoked everywhere `PDR_F` or `PDR_R` changes:

* Either PDR `<= 0.0f` → `ETX = MESH_ETX_INF` (`99.99`, dead-link sentinel).
* Otherwise `ETX = 1.0 / (PDR_F * PDR_R)`, clamped at `MESH_ETX_MAX` (`99.9`).

---

## 4. Update 2: Invalidate Stale Metrics When a Node Goes OFFLINE

### The bug

When `node_table_refresh_status()` marked a neighbor `OFFLINE` (no packets for `MESH_NODE_TIMEOUT_MS = 10000 ms`), `link_metrics` kept displaying the last measured `PDR_F`, `PDR_R`, `ETX` and `RTT AVG` — numbers from before the disconnect.

### The fix

In `node_table_refresh_status()`, the instant a node transitions `ONLINE -> OFFLINE` (under `s_table_mutex`), `link_metrics_invalidate_peer(node_id)` is called (under `s_metrics_mutex` — lock order **node table → link metrics**, never inverted, so no deadlock):

* `PDR_F = 0.0f`, `PDR_R = 0.0f`
* `ETX = MESH_ETX_INF` (`99.99`)
* `last_rtt_us = 0`, `avg_rtt_us = 0.0f`, `min_rtt_us = 0`, `max_rtt_us = 0`
* Probe counters cleared; sliding window zeroed; sequence state cleared (`pdr_seq_initialized = false`)

### Serial printers

* **Node table summary** (`node_table_print_summary()`): new columns `PDR_F | PDR_R | ETX | RTT AVG(us)`. OFFLINE rows show `0.0%`, `0.0%`, `INF`, `---`.
* **Link metrics report** (`link_metrics_print_report()`): invalidated peers print `0.0%` PDR and `INF` for ETX (RTT shows `---` when no samples).

### Recovery

Because `pdr_seq_initialized` is cleared on invalidation, a returning node's first packet seeds a fresh window — a single stray beacon does **not** reuse stale pre-disconnect metrics; `PDR_F` rebuilds from fresh packets only.

---

## 5. Update 3: Send Probe + Toggle Remote BLUE LED on Button Press

### Onboard BLUE LED (`LED_ID_1` / D1 / GPIO 1)

The onboard BLUE user LED is already exposed as `LED_ID_1` (`PIN_LED_1`, D1 / GPIO 1) in `include/pin_config.h` and `src/drivers/led_driver.c` — no new driver or pin was required. `LED_ID_1` uses the same active-HIGH GPIO output as `LED_ID_0` and is initialized OFF by `led_driver_init()`. This is the target of `CMD_TOGGLE_BLUE_LED`.

### Packet protocol (`mesh_types.h`, `packet_protocol.h/.c`)

* `mesh_cmd_type_t`: new `CMD_TOGGLE_BLUE_LED = 0x02` (toggle onboard BLUE LED, carried inside `PKT_TYPE_PROBE`).
* `probe_payload_t`: new trailing field `uint8_t probe_cmd` — `0` = none, `CMD_TOGGLE_BLUE_LED` = remote BLUE LED toggle. `packet_build_probe()` already serializes the full struct, so no wire-format breaker: `sizeof(probe_payload_t)` grows from 10 to 11 bytes (still well under `MESH_MAX_PAYLOAD = 180`).
* `packet_build_probe()` doc updated to describe `probe_cmd`.

### Button flow (`main.c`)

1. User presses the physical button (D2 / GPIO 2) → `button_wait_for_press()` (ISR + debounce, unchanged in `button_driver.c`).
2. `button_task` finds the first ONLINE peer and launches the 20-probe burst. **Probe #1 sets `probe_cmd = CMD_TOGGLE_BLUE_LED`**; probes 2..20 send `0x00`.
3. On the receiving peer, `radio_rx_task`'s `PKT_TYPE_PROBE` case: if `probe_cmd == CMD_TOGGLE_BLUE_LED`, it calls `led_toggle(LED_ID_BLUE)` and logs it — **then immediately sends back `PROBE_ACK` exactly as before**, so RTT and PDR measurements continue working identically.
4. Every valid inbound packet (including beacons) also advances the sender's sliding forward-PDR window (Update 1), so the burst doubles as a live PDR measurement.

The existing `PKT_TYPE_CMD` path was extended so `target_led == 2` also targets `LED_ID_BLUE`.

---

## 6. Synchronization (FreeRTOS Mutexes)

| Mutex | Protects | Taken by |
|-------|----------|----------|
| `s_table_mutex` (`node_table.c`) | Neighbor table | `node_table_*`, `node_table_refresh_status()` → calls `link_metrics_invalidate_peer()` |
| `s_metrics_mutex` (`link_metrics.c`) | Link metrics table + pending probes + PDR windows | All `link_metrics_*` |
| `s_seq_mux` (`packet_protocol.c`) | Monotonic packet sequence counter | `packet_next_seq()` |

Lock ordering: **node table → link metrics** (only nesting point is `refresh_status()` → `invalidate_peer()`). No path takes the metrics mutex and then the table mutex → deadlock-free. All blocking calls use `portMAX_DELAY` from task context; ISRs never take mutexes (ISRs only push to queues).

---

## 7. Packet Changes Summary

| Packet | Field change | Purpose |
|--------|--------------|---------|
| `PKT_TYPE_PROBE` | `probe_payload_t.probe_cmd` (`uint8_t`, appended) | Carries `CMD_TOGGLE_BLUE_LED` (0x02) on button-triggered probe #1 |
| `PKT_TYPE_CMD` | `mesh_cmd_type_t` gains `CMD_TOGGLE_BLUE_LED = 0x02`; `target_led` accepts 2 | Remote toggle of onboard BLUE LED via command packets too |
| Wire size | `probe_payload_t`: 10 → 11 bytes | Still ≤ `MESH_MAX_PAYLOAD` (180); `packet_build_probe()` uses `sizeof()` |

---

## 8. Live Console Output (Example)

**Node table summary (peer goes OFFLINE after timeout):**
```
==========================================================================================
                                MESHNET NODE TABLE SUMMARY
 Local Node: 0x8A3F12C4 | MAC: 84:FC:E6:11:22:33 | Table Limit: 10 nodes
------------------------------------------------------------------------------------------
 SLOT |  NODE ID   |        MAC        |  STATUS | RSSI (dBm) | AGE (ms) | RX PACKETS |  PDR_F | PDR_R |   ETX   | RTT AVG(us)
--------------------------------------------------------------------------------------------------------------------------
  00  | 0x4B2C89A1 | 84:FC:E6:AA:BB:CC | ONLINE  |    -42     |     450  |         18 | 100.0% | 100.0% |    1.00 |    1250.0
  01  | 0x9F10DE34 | 84:FC:E6:DD:EE:FF | OFFLINE |    -78     |   12400  |          4 |   0.0% |   0.0% |    INF  |     ---
------------------------------------------------------------------------------------------
 Summary: 2 Active Node(s) (1 Online, 1 Offline)
==========================================================================================
```

**Link metrics report (silent peer decaying):**
```
 0x9F10DE34 |   -78    |   -78.0  |   0.0% |   0.0% |   INF  |   ---  | 0 / 0
```
`PDR_F` no longer sticks at 100.0% during silence; as missed-beacon zeros fill the window it decays toward 0.0% and `ETX` shows `INF`.

**Button press (Board A):**
```
[BTN PRESSED] Starting 20-packet measurement probe burst to Node 0x4B2C89A1 (probe #1 carries CMD_TOGGLE_BLUE_LED -> remote BLUE LED toggle)...
```
**Receiver (Board B):**
```
[PROBE RX] CMD_TOGGLE_BLUE_LED received -> toggled onboard BLUE LED
[PROBE RX] seq=1 from Node 0x8A3F12C4 (RSSI: -42 dBm, PDR_F: 100.0%) -> Sent PROBE_ACK
...
[PROBE_ACK RX] seq=1 from Node 0x4B2C89A1 | RTT: 3400 us (avg: 3400.0) | ... ETX: 1.00
```

---

## 9. Build Metrics

| Metric | Utilized | Capacity | Percentage | Status |
|--------|----------|----------|------------|--------|
| RAM (Internal SRAM) | - | 327,680 Bytes | - | Verify with `pio run` |
| Flash Memory | - | 1,048,576 Bytes | - | Verify with `pio run` |
| Neighbor capacity | 10 nodes | `MESH_MAX_NODES` | Configurable | Unchanged |
| PDR window RAM | 20 entries × 10 peers | ~400 bytes | - | Added |
| Synchronization | FreeRTOS mutexes | Zero busy-waits | - | Unchanged pattern |

> **Build verification note:** PlatformIO (`pio run -e seeed_xiao_esp32c6`) was not runnable in this environment (no PlatformIO/ESP-IDF toolchain installed on this machine). All changes were statically reviewed for syntax, type consistency, format-specifier correctness, and lock ordering against the ESP-IDF v5.5 APIs already used by the codebase. Run `pio run -e seeed_xiao_esp32c6` on a machine with the ESP-IDF toolchain to fill in the RAM/Flash figures above; the expected delta is small (~1-2% flash, ~400 bytes RAM for the PDR windows).

---

## 10. How to Test

1. Flash the firmware onto two Seeed XIAO ESP32-C6 boards (`pio run -t upload`).
2. **PDR decay**: let both nodes exchange beacons, then power off one board. Watch the surviving node's node-table/metrics printouts every ~6 s: the offline peer's `PDR_F` decays toward `0.0%` and `ETX` shows `INF`; its table row flips to `OFFLINE` after the timeout.
3. **Recovery**: power the second board back on — its row returns to `ONLINE` and metrics rebuild from fresh packets (no stale numbers).
4. **BLUE LED toggle**: press the button on Board A — Board B's onboard LED (GPIO 15) toggles once, and Board A still receives `PROBE_ACK` with RTT/PDR/ETX.
5. **Packet loss**: attenuate/shield one radio; the sequence-gap logic records missed packets and `PDR_F` drops below 100.0% immediately.

---

## 11. Files Changed

`include/config.h`, `include/mesh_types.h`, `include/link_metrics.h`, `include/packet_protocol.h`, `src/monitoring/link_metrics.c`, `src/identity/node_table.c`, `src/main.c`, `DOCS/API_DOCS.md`, `DOCS/Phase1/Stage4.md` (new)

`include/pin_config.h`, `include/led_driver.h`, `src/drivers/led_driver.c` required no changes — the onboard BLUE LED is already `LED_ID_1` (`PIN_LED_1` / D1 / GPIO 1). `button_driver.c` required no changes — its ISR + debounce already feeds `button_task`, which now triggers the toggle-carrying probe burst.

Stage 4 extends the Stage 4 measurement system with honest PDR decay, correct offline invalidation, and the probe-triggered remote BLUE LED toggle — ready for Stage 5 (multi-hop routing / mesh forwarding).
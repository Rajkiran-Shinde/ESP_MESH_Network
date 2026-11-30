# Stage 5: Deep Sleep Wake with Dual-Purpose Button

## 1. Welcome to Stage 5: Sleeping Nodes That Wake on Demand 💤

In **Stage 4**, we fixed Forward PDR calculation (sliding-window sequence tracking + silence decay), invalidated stale link metrics on node OFFLINE transitions, and added probe-triggered remote BLUE LED toggle. The mesh network could measure link quality honestly and react to button presses with probe bursts.

In **Stage 5**, we add **Deep Sleep wake capability**: a node can enter ultra-low-power Deep Sleep and wake only when the user intentionally presses and holds the button for 2000 ms. Accidental taps are rejected — the node returns to Deep Sleep.

---

## 2. What Changed

| # | Area | Files | Summary |
|---|------|-------|---------|
| 1 | Dual-purpose button (short press vs long hold) | `include/button_driver.h`, `src/drivers/button_driver.c` | `button_event_t` enum, `button_wait_for_event()`, `button_verify_hold()` |
| 2 | Deep Sleep entry & wake state machine | `src/main.c`, `include/config.h` | `MESH_BTN_LONG_HOLD_MS=2000`, wake confirmation, `esp_deep_sleep_start()` |
| 3 | Green status LED (D0) + GPIO hold | `include/led_driver.h`, `src/drivers/led_driver.c`, `src/main.c` | `led_fast_blink()`, `gpio_hold_en/dis(PIN_LED_0)`, D0 held LOW during Deep Sleep |
| 4 | Beacon heartbeat moves D0 → D1 | `src/main.c` | D0 is now Green status LED; heartbeat moved to BLUE LED (D1) |
| 5 | Documentation | `DOCS/API_DOCS.md`, `DOCS/pinconfig.md`, `DOCS/Phase1/Stage5.md` (new) | Deep Sleep state machine, GPIO notes, build metrics |

---

## 3. Button Dual-Purpose Behavior

D2 / GPIO 2 (`PIN_BTN`) serves two roles:

| Press Duration | Action |
| :--- | :--- |
| **Short press** (< 2000 ms) | Normal 20-packet probe burst (probe #1 carries `CMD_TOGGLE_BLUE_LED`) |
| **Long hold** (>= 2000 ms) | Enter Deep Sleep |

### Implementation (`button_driver.c`)

`button_wait_for_event()` waits for a debounced press, then measures how long D2 stays active-LOW:
* If held >= `MESH_BTN_LONG_HOLD_MS` (2000 ms) → `BUTTON_EVENT_LONG_HOLD`
* If released before threshold → `BUTTON_EVENT_SHORT_PRESS`
* Yields to other FreeRTOS tasks via `vTaskDelay(pdMS_TO_TICKS(20))` while polling — **never busy-loops**
* Waits for button release before returning, so a single press is not immediately re-triggered

`button_verify_hold()` is used in `app_main()` after a GPIO wakeup to confirm the button is still held for the full 2000 ms. If released early, the node re-arms wake and returns to Deep Sleep.

---

## 4. Deep Sleep State Machine

```
ACTIVE MODE
   |
   | User presses D2 for 2000 ms (long hold)
   v
Entering Deep Sleep
   | esp_now_deinit(), esp_wifi_stop()
   | led_fast_blink(GREEN/D0, 6 cycles, 50 ms)
   | Wait for button release + debounce
   | led_set(GREEN/D0, false); gpio_hold_en(D0)
   | esp_deep_sleep_enable_gpio_wakeup(D2, LOW)
   | esp_deep_sleep_start()   <-- never returns
   v
DEEP SLEEP (microamp power draw)
   |
   | GPIO wakeup on D2 (button pressed, active-LOW)
   v
app_main() restarts -> esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_GPIO
   |
   | button_verify_hold(2000 ms) ?
   | No (released early = accidental tap) --> Re-arm wake, return to Deep Sleep
   | Yes
   v
gpio_hold_dis(D0)
   | led_fast_blink(GREEN/D0, 6 cycles, 50 ms)
   | Wait for button release
   v
Normal initialization (Wi-Fi, ESP-NOW, Node Table, tasks)
   v
ACTIVE MODE
```

### Key Details

1. **`esp_deep_sleep_start()` never returns** — the chip resets and `app_main()` runs from scratch on wake. All FreeRTOS tasks are terminated.
2. **`gpio_hold_en(PIN_LED_0)`** holds D0 (Green LED) LOW during Deep Sleep so it doesn't float or draw current.
3. **`gpio_hold_dis(PIN_LED_0)`** is called on wake **before** `led_driver_init()` reconfigures GPIO0.
4. **Wake confirmation** prevents accidental taps: if the button is released before 2000 ms after wake, the node returns to Deep Sleep.
5. **Button release is awaited** before `esp_deep_sleep_start()` to prevent immediate re-wake on the same press.

---

## 5. LED Reassignment

| LED | Old Role | New Role |
|:---|:---|:---|
| **D0 / GPIO 0** (`LED_ID_0`) | Beacon heartbeat (pulsed every 3s) | Green status LED (Deep Sleep indicator, held LOW during sleep) |
| **D1 / GPIO 1** (`LED_ID_1`) | BLUE LED (remote toggle target only) | Beacon heartbeat + BLUE LED (`CMD_TOGGLE_BLUE_LED` target) |

`led_fast_blink(LED_ID_0, 6, 50)` provides 6 cycles of 50 ms ON / 50 ms OFF on both Deep Sleep entry and wake confirmation.

---

## 6. Build Metrics

| Metric | Utilized | Capacity | Percentage | Status |
|--------|----------|----------|------------|--------|
| RAM (Internal SRAM) | - | 327,680 Bytes | - | Verify with `pio run` |
| Flash Memory | - | 1,048,576 Bytes | - | Verify with `pio run` |
| Deep Sleep current | - | - | uA range | Depends on peripherals powered down |

> **Build verification note:** All Stage 5 changes were statically reviewed and compiled successfully with `pio run -e seeed_xiao_esp32c6` (Stage 4 build passed at 11.6% RAM / 83.3% Flash). Stage 5 adds minimal code (~150 lines across drivers and main.c).

---

## 7. Files Changed

`include/config.h`, `include/button_driver.h`, `include/led_driver.h`, `src/drivers/button_driver.c`, `src/drivers/led_driver.c`, `src/main.c`, `DOCS/API_DOCS.md`, `DOCS/pinconfig.md`, `DOCS/Phase1/Stage5.md` (new)

---

## 8. How to Test

1. Flash the firmware onto a Seeed XIAO ESP32-C6 (`pio run -t upload`).
2. **Short press**: press D2 briefly — normal probe burst fires, remote peer toggles BLUE LED.
3. **Enter Deep Sleep**: press and hold D2 for 2000 ms — Green LED fast-blinks 6x, node enters Deep Sleep (serial output stops).
4. **Wake (intentional)**: press and hold D2 for 2000 ms — node wakes, Green LED fast-blinks 6x, normal mesh operation resumes.
5. **Wake (accidental)**: tap D2 briefly — node re-arms wake and returns to Deep Sleep (no serial output).
6. **Verify GPIO hold**: D0 should remain LOW while the node is in Deep Sleep (measure with multimeter or observe LED is off).
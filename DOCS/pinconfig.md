# XIAO ESP32-C6 Pin Configuration & Hardware Mapping Reference

This document serves as the **single source of truth** for all pin mappings, GPIO allocations, ports, and peripheral assignments on the **Seeed Studio XIAO ESP32-C6** board used in this mesh network project.

---

## 1. Master Pinout Table (Quick Reference Cheat Sheet)

| Board Pin (Silkscreen) | ESP32-C6 GPIO | Direction | Logical Level | Project Function / Peripherals | Firmware Macro in `pin_config.h` | Target Stage |
| :---: | :---: | :---: | :---: | :--- | :--- | :---: |
| **D0** | `GPIO 0` | Output | Active-HIGH (3.3V) | **Green Status LED** (Deep Sleep indicator; held LOW during Deep Sleep) | `PIN_LED_0` | Stage 1A / Stage 5 |
| **D1** | `GPIO 1` | Output | Active-HIGH (3.3V) | **BLUE LED** (Beacon heartbeat + `CMD_TOGGLE_BLUE_LED` target) | `PIN_LED_1` | Stage 1A / Stage 4 |
| **D2** | `GPIO 2` | Input | Active-LOW (0V) | **User Push Button + Deep Sleep Wake** (Internal Pull-Up) | `PIN_BTN` | Stage 1A / Stage 5 |
| **D3** | `GPIO 21` | Configurable | - | Available GPIO / LP_GPIO21 | - | Unassigned |
| **D4** | `GPIO 22` | Bi-directional| Open Drain / 3.3V | **I2C SDA** (INA219 Current Sensor) | `PIN_I2C_SDA` | Stage 4 |
| **D5** | `GPIO 23` | Output (Clock)| Open Drain / 3.3V | **I2C SCL** (INA219 Current Sensor) | `PIN_I2C_SCL` | Stage 4 |
| **D6** | `GPIO 19` | Output | 3.3V TTL | UART0 TX / Serial Monitor | - | System |
| **D7** | `GPIO 20` | Input | 3.3V TTL | UART0 RX / Serial Monitor | - | System |
| **D8** | `GPIO 18` | Configurable | - | SPI MOSI / General Purpose | - | Unassigned |
| **D9** | `GPIO 17` | Configurable | - | SPI MISO / General Purpose | - | Unassigned |
| **D10**| `GPIO 16` | Configurable | - | SPI SCK / General Purpose | - | Unassigned |
| *Internal* | `GPIO 3` | Output | Active-LOW | **RF Switch Power Enable** | `PIN_RF_SWITCH_EN` | Stage 1A |
| *Internal* | `GPIO 14`| Output / In | Low / High | **RF Antenna Path Selector** | `PIN_RF_ANT_SELECT`| Stage 1A |
| *Internal* | `GPIO 15`| Output | Active-LOW | Onboard Yellow User LED ('U') | - | Hardware Test |
| *Internal* | `GPIO 9` | Input | Active-LOW | Onboard BOOT Button | - | System Boot |

---

## 2. Subsystem Breakdown & Wiring Details

### 2.1 External LED Indicators (Stage 1A)
* **D0 (`GPIO_NUM_0`)**: Designated as `PIN_LED_0`.
* **D1 (`GPIO_NUM_1`)**: Designated as `PIN_LED_1`.
* **Configuration**: Digital Push-Pull Output (`GPIO_MODE_OUTPUT`), no internal pull resistors.
* **Electrical Behavior**:
  * Write `1` (3.3V) $\rightarrow$ LED ON
  * Write `0` (0V) $\rightarrow$ LED OFF

---

### 2.2 User Push Button (Stage 1A)
* **D2 (`GPIO_NUM_2`)**: Designated as `PIN_BTN`.
* **Configuration**: Digital Input (`GPIO_MODE_INPUT`) with internal pull-up enabled (`GPIO_PULLUP_ENABLE`).
* **Electrical Behavior**:
  * Idle / Released: Reads `1` (HIGH, 3.3V through internal pull-up).
  * Pressed: Connects D2 to GND $\rightarrow$ Reads `0` (LOW, 0V).
* **Hardware Caution**: GPIO 2 is also an ESP32-C6 strapping pin. Ensure the button is not held down to GND during power-on reset if attempting standard boot mode.

---

### 2.3 Onboard SPDT RF Antenna Switch (Stage 1A)
The Seeed Studio XIAO ESP32-C6 integrates an electronic RF switch allowing firmware to select between the onboard ceramic antenna and an external U.FL connector.

* **RF Switch Enable**: `GPIO 3` (`PIN_RF_SWITCH_EN`)
* **RF Path Select**: `GPIO 14` (`PIN_RF_ANT_SELECT`)

#### RF Switch Truth Table:
| `PIN_RF_SWITCH_EN` (GPIO 3) | `PIN_RF_ANT_SELECT` (GPIO 14) | Active RF Path | Recommended Use Case |
| :---: | :---: | :--- | :--- |
| **0 (LOW)** | **0 (LOW)** | **Onboard Ceramic Chip Antenna** | Default operation, compact mobile node |
| **0 (LOW)** | **1 (HIGH)** | **External U.FL Antenna Connector** | Long-range testing with dipole / high-gain antenna |
| **1 (HIGH)** | Any | Switch Disabled (High-Z) | Low-power sleep modes |

> [!WARNING]
> When `ANTENNA_EXTERNAL_UFL` is selected (GPIO 14 = 1), ensure a compatible 2.4 GHz external antenna is securely connected to the U.FL connector to avoid RF reflection.

---

### 2.4 INA219 Current & Power Sensor Bus (Stage 4)
* **D4 (`GPIO_NUM_22`)**: Designated as `PIN_I2C_SDA` (I2C Serial Data).
* **D5 (`GPIO_NUM_23`)**: Designated as `PIN_I2C_SCL` (I2C Serial Clock).
* Used for real-time power profiling, battery voltage monitoring, and current draw measurement in later stages.

---

### 2.5 Deep Sleep GPIO Notes (Stage 5)

* **D0 / `GPIO_NUM_0` (Green Status LED)**: Driven LOW and `gpio_hold_en()` is called before `esp_deep_sleep_start()` so the LED stays off during Deep Sleep. On wake, `gpio_hold_dis()` is called before `led_driver_init()` reconfigures the pin. Fast-blinks (6 cycles @ 50 ms) on both Deep Sleep entry and wake confirmation.
* **D2 / `GPIO_NUM_2` (Button + Wake)**: Active-LOW input with internal pull-up. Configured as a Deep Sleep wakeup source via `esp_deep_sleep_enable_gpio_wakeup(BIT(GPIO_NUM_2), ESP_GPIO_WAKEUP_GPIO_LOW)`. Serves dual purpose: short press triggers probe burst; 2000 ms press-and-hold enters Deep Sleep.
> **Hardware Caution**: GPIO 2 is an ESP32-C6 strapping pin. Ensure the button is not held to GND during power-on reset if attempting standard boot mode. During Deep Sleep, the button must be released before `esp_deep_sleep_start()` to avoid immediate re-wake.

---

## 3. C Header Implementation (`include/pin_config.h`)

All pin definitions are centralized in [`include/pin_config.h`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/include/pin_config.h):

```c
#ifndef PIN_CONFIG_H
#define PIN_CONFIG_H

#include "driver/gpio.h"

// External LEDs (Active-HIGH)
#define PIN_LED_0           GPIO_NUM_0   // D0
#define PIN_LED_1           GPIO_NUM_1   // D1

// User Push Button (Active-LOW with internal pull-up)
#define PIN_BTN             GPIO_NUM_2   // D2

// INA219 I2C Bus (Stage 4)
#define PIN_I2C_SDA         GPIO_NUM_22  // D4
#define PIN_I2C_SCL         GPIO_NUM_23  // D5

// Onboard Ceramic Antenna RF Switch
#define PIN_RF_SWITCH_EN    GPIO_NUM_3   // LOW = RF switch enabled
#define PIN_RF_ANT_SELECT   GPIO_NUM_14  // LOW = Onboard ceramic antenna

#endif // PIN_CONFIG_H
```

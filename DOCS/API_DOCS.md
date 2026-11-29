# Mesh Network V1.0 - API Documentation

This document provides a comprehensive reference of all project-level drivers, subsystems, and underlying ESP-IDF APIs used in the firmware.

---

## Table of Contents
1. [LED Driver Subsystem](#1-led-driver-subsystem)
2. [RF Antenna Switch Subsystem](#2-rf-antenna-switch-subsystem)
3. [GPIO & Button Subsystem](#3-gpio--button-subsystem)
4. [Wi-Fi Layer 1 & PHY Subsystem](#4-wi-fi-layer-1--phy-subsystem)
5. [NVS (Non-Volatile Storage) Subsystem](#5-nvs-non-volatile-storage-subsystem)

---

## 1. LED Driver Subsystem

* **Category:** Peripherals / Actuators
* **Tag:** `#LED` `#GPIO` `#Layer1`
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
* **Parameters:** None
* **Return Value:** None
* **Example:**
```c
#include "led_driver.h"

void app_main(void)
{
    led_driver_init(); // LEDs D0 and D1 initialized to LOW (OFF)
}
```

---

#### `led_set()`
* **Signature:** `void led_set(led_id_t id, bool on)`
* **Description:** Sets the state of the designated LED.
* **Parameters:**
  * `id` (`led_id_t`): Target LED identifier (`LED_ID_0` or `LED_ID_1`).
  * `on` (`bool`): `true` to illuminate (Active-HIGH, 3.3V), `false` to turn off (0V).
* **Return Value:** None
* **Example:**
```c
// Turn ON LED 0 (D0) and turn OFF LED 1 (D1)
led_set(LED_ID_0, true);
led_set(LED_ID_1, false);
```

---

#### `led_toggle()`
* **Signature:** `void led_toggle(led_id_t id)`
* **Description:** Reads the cached software state of the designated LED and inverts its output.
* **Parameters:**
  * `id` (`led_id_t`): Target LED identifier (`LED_ID_0` or `LED_ID_1`).
* **Return Value:** None
* **Example:**
```c
// Toggle LED 1 state every 500ms
while (1) {
    led_toggle(LED_ID_1);
    vTaskDelay(pdMS_TO_TICKS(500));
}
```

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
Selects the RF signal path routed by the onboard Single-Pole Double-Throw (SPDT) RF switch.

---

### Functions

#### `antenna_driver_init()`
* **Signature:** `esp_err_t antenna_driver_init(mesh_antenna_t default_ant)`
* **Description:** Configures GPIO 3 (`PIN_RF_SWITCH_EN`) and GPIO 14 (`PIN_RF_ANT_SELECT`) with `GPIO_MODE_INPUT_OUTPUT`, powers ON the RF switch IC by pulling `PIN_RF_SWITCH_EN` LOW, and routes the RF path to the chosen default antenna.
* **Parameters:**
  * `default_ant` (`mesh_antenna_t`): `ANTENNA_ONBOARD_PCB` or `ANTENNA_EXTERNAL_UFL`.
* **Return Value:**
  * `ESP_OK`: Successful configuration.
  * `ESP_ERR_INVALID_ARG`: Invalid pin assignment.
* **Example:**
```c
#include "antenna_driver.h"

esp_err_t ret = antenna_driver_init(ANTENNA_ONBOARD_PCB);
if (ret != ESP_OK) {
    ESP_LOGE("RF", "Antenna init failed!");
}
```

---

#### `antenna_select()`
* **Signature:** `esp_err_t antenna_select(mesh_antenna_t ant)`
* **Description:** Switches the RF path dynamically between the onboard ceramic antenna and external U.FL connector.
* **Parameters:**
  * `ant` (`mesh_antenna_t`): Target antenna (`ANTENNA_ONBOARD_PCB` or `ANTENNA_EXTERNAL_UFL`).
* **Return Value:**
  * `ESP_OK`: Switched successfully.
  * `ESP_ERR_INVALID_STATE`: Driver called before `antenna_driver_init()`.
  * `ESP_ERR_INVALID_ARG`: Unrecognized antenna enum value.
* **Example:**
```c
// Switch to external antenna with warning check
antenna_select(ANTENNA_EXTERNAL_UFL);
```

---

#### `antenna_get_active()`
* **Signature:** `mesh_antenna_t antenna_get_active(void)`
* **Description:** Directly reads the hardware logic level on GPIO 14 to verify the current physical RF switch state.
* **Parameters:** None
* **Return Value:**
  * `ANTENNA_EXTERNAL_UFL` if GPIO 14 reads HIGH.
  * `ANTENNA_ONBOARD_PCB` if GPIO 14 reads LOW.
* **Example:**
```c
mesh_antenna_t current = antenna_get_active();
ESP_LOGI("RF", "Active antenna: %s", (current == ANTENNA_ONBOARD_PCB) ? "PCB" : "U.FL");
```

---

## 3. GPIO & Button Subsystem

* **Category:** Input / Human-Machine Interface
* **Tag:** `#Button` `#GPIO` `#Input`
* **Source Files:** [`include/pin_config.h`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/include/pin_config.h), [`src/main.c`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/src/main.c)

### Functions

#### `init_button()`
* **Signature:** `static void init_button(void)`
* **Description:** Configures `PIN_BTN` (D2 / GPIO 2) as a digital input with internal pull-up enabled and pull-down disabled.
* **Electrical Logic:** Active-LOW (Unpressed = Logic 1 / 3.3V, Pressed = Logic 0 / 0V).
* **Parameters:** None
* **Return Value:** None
* **Example:**
```c
init_button();
if (gpio_get_level(PIN_BTN) == 0) {
    // Button is actively pressed
}
```

---

## 4. Wi-Fi Layer 1 & PHY Subsystem

* **Category:** Wireless Networking
* **Tag:** `#WiFi` `#PHY` `#ESP-IDF` `#ChannelLock`
* **Header Files:** `<esp_wifi.h>`, `<esp_netif.h>`, `<esp_event.h>`, `<esp_mac.h>`

### Key Functions Used

#### `esp_netif_init()`
* **Signature:** `esp_err_t esp_netif_init(void)`
* **Description:** Initializes the underlying TCP/IP stack network interface abstraction layer. Must be called once during system boot.

#### `esp_event_loop_create_default()`
* **Signature:** `esp_err_t esp_event_loop_create_default(void)`
* **Description:** Creates the system default event loop used by Wi-Fi, Ethernet, and system event dispatchers.

#### `esp_wifi_init(const wifi_init_config_t *config)`
* **Signature:** `esp_err_t esp_wifi_init(const wifi_init_config_t *config)`
* **Description:** Allocates Wi-Fi driver resources, initializes Wi-Fi tasks, and starts the internal 802.11 MAC/PHY core.
* **Parameters:** Pointer to `wifi_init_config_t` initialized via `WIFI_INIT_CONFIG_DEFAULT()`.

#### `esp_wifi_set_storage(wifi_storage_t storage)`
* **Signature:** `esp_err_t esp_wifi_set_storage(wifi_storage_t storage)`
* **Description:** Determines whether Wi-Fi configuration (SSID, channel, credentials) is saved to Flash NVS or RAM.
* **Usage:** `WIFI_STORAGE_RAM` is selected to avoid Flash write cycles and maximize flash longevity in mesh applications.

#### `esp_wifi_set_mode(wifi_mode_t mode)`
* **Signature:** `esp_err_t esp_wifi_set_mode(wifi_mode_t mode)`
* **Description:** Sets operating mode: `WIFI_MODE_STA` (Station), `WIFI_MODE_AP` (SoftAP), or `WIFI_MODE_APSTA`.
* **Usage in Stage 1A:** Configured as `WIFI_MODE_STA`.

#### `esp_wifi_set_channel(uint8_t primary, wifi_second_chan_t second)`
* **Signature:** `esp_err_t esp_wifi_set_channel(uint8_t primary, wifi_second_chan_t second)`
* **Description:** Locks the radio to a fixed channel (e.g., Channel 6) with `WIFI_SECOND_CHAN_NONE` (20 MHz standard channel width).
* **Importance:** In peer-to-peer / mesh communications without access points, all participating nodes must be locked to the exact same RF channel.

#### `esp_read_mac(uint8_t *mac, esp_mac_type_t type)`
* **Signature:** `esp_err_t esp_read_mac(uint8_t *mac, esp_mac_type_t type)`
* **Description:** Reads the factory pre-programmed 6-byte hardware MAC address for a given interface (`ESP_MAC_WIFI_STA`).
* **Parameters:**
  * `mac`: 6-byte output buffer.
  * `type`: Interface type (`ESP_MAC_WIFI_STA`).

---

## 5. NVS (Non-Volatile Storage) Subsystem

* **Category:** System Storage
* **Tag:** `#NVS` `#Flash` `#Calibration`
* **Header File:** `<nvs_flash.h>`

### Functions

#### `nvs_flash_init()`
* **Signature:** `esp_err_t nvs_flash_init(void)`
* **Description:** Initializes default NVS partition. Mandatory for ESP32 Wi-Fi RF calibration data retrieval.
* **Self-Healing Pattern:**
```c
esp_err_t ret = nvs_flash_init();
if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    ESP_ERROR_CHECK(nvs_flash_erase());
    ret = nvs_flash_init();
}
ESP_ERROR_CHECK(ret);
```

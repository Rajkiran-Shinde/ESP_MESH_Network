# Stage 1A: Hardware Bring-Up, RF Switch & Wi-Fi Layer 1 Foundation

## 1. Overview & Objectives

**Stage 1A** establishes the physical and low-level communication foundation for the custom ESP32-C6 mesh network node. The purpose of this stage is to validate the hardware platform, initialize critical drivers, ensure RF path control, and prepare the node for raw packet communication (such as ESP-NOW or IEEE 802.15.4 / custom PHY frame exchange) without dependency on external Wi-Fi routers.

### Key Milestones Completed in Stage 1A:
- [x] **Workspace & Toolchain Validation**: ESP-IDF v5.5.3 toolchain verification via PlatformIO on RISC-V architecture.
- [x] **Git & CMake Integration Fix**: Resolved the ESP-IDF `grabRef.cmake` uncommitted repository build issue.
- [x] **Modular Driver Architecture**: Decoupled hardware control into separate drivers (`led_driver`, `antenna_driver`) and centralized pin mapping (`pin_config.h`).
- [x] **Dual LED Output Driver**: Configured GPIO0 (D0) and GPIO1 (D1) with active-high push-pull logic.
- [x] **Tactile Push Button Input**: Configured GPIO2 (D2) with internal pull-up and active-low input sensing.
- [x] **RF Antenna Switch Driver**: Implemented SPDT switch control for dynamic toggling between the onboard ceramic antenna and external U.FL connector.
- [x] **Wi-Fi Layer 1 & Fixed Channel Locking**: Station-mode initialization, zero-flash-wear RAM storage, and channel lockdown to Channel 6 for mesh synchronization.
- [x] **Hardware Diagnostic Loop**: Interactive diagnostic routine verifying button press, alternating LED phases, and serial logging.

---

## 2. Hardware Environment & Specifications

| Property | Details |
| :--- | :--- |
| **Development Board** | Seeed Studio XIAO ESP32-C6 |
| **Microcontroller** | ESP32-C6FH4 (Single-core 32-bit RISC-V @ 160 MHz) |
| **Wireless Transceiver** | 2.4 GHz Wi-Fi 6 (802.11 ax/b/g/n), Bluetooth 5 (LE), IEEE 802.15.4 (Zigbee / Thread) |
| **Memory** | 320 KB SRAM, 512 KB ROM, 4 MB On-Chip Flash |
| **Framework** | ESP-IDF (Espressif IoT Development Framework) v5.5.3 |
| **Build System** | PlatformIO Core with CMake & Ninja |

---

## 3. Development Journey & Work Progress

### Phase 1: Workspace Verification & Initial LED Blink
- Initialized PlatformIO environment targeting `seeed_xiao_esp32c6` with `framework = espidf`.
- Built an initial verification firmware to blink the user LED on **D1 (GPIO 1)** using FreeRTOS tasks and `driver/gpio.h`.
- Confirmed RISC-V toolchain (`riscv32-esp-elf-gcc 14.2.0`), ESP-IDF 5.5.3 components, and ESP32-C6 ROM linking.

### Phase 2: Resolving the CMake / Git Revision Hook Failure
During build verification, the following CMake error blocked compilation:
```text
CMake Error at .pio/build/seeed_xiao_esp32c6/CMakeFiles/git-data/grabRef.cmake:48 (file):
  file failed to open for reading (No such file or directory):
    D:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/.pio/build/seeed_xiao_esp32c6/CMakeFiles/git-data/head-ref
```
- **Root Cause**: `git init` was run in the workspace, creating a `.git` folder, but no commit had been performed. ESP-IDF's `GetGitRevisionDescription.cmake` attempted to dereference `refs/heads/master`, which does not exist prior to the initial commit.
- **Resolution**: Created the initial Git commit (`git add . && git commit -m "Initial commit"`). With the branch reference created, CMake succeeded and full compilation resumed.

### Phase 3: Project Modularization
The codebase was refactored into a clean, layered embedded structure:
```text
Mesh_Net_V1.0/
├── DOCS/
│   ├── Stage1A.md       # Stage 1A Journey & Architecture
│   ├── API_DOCS.md      # API Reference & Data Structures
│   └── pinconfig.md     # Hardware Pinout & Port Mappings
├── include/
│   ├── pin_config.h     # Single source of truth for all GPIO definitions
│   ├── led_driver.h     # LED abstraction API
│   └── antenna_driver.h # RF antenna switch control API
├── src/
│   ├── CMakeLists.txt   # Component source registration & include paths
│   ├── main.c           # Stage 1A system orchestration & hardware test loop
│   └── drivers/
│       ├── led_driver.c     # Dual-LED GPIO configuration and state management
│       └── antenna_driver.c # SPDT RF switch GPIO logic
└── platformio.ini       # PlatformIO project configuration
```

### Phase 4: RF Antenna Switch Control
The Seeed Studio XIAO ESP32C6 features an onboard SPDT RF switch circuit connected to:
- `PIN_RF_SWITCH_EN` (GPIO 3): Power enable for the switch IC (Active-LOW).
- `PIN_RF_ANT_SELECT` (GPIO 14): RF path selector (LOW = Onboard Ceramic, HIGH = External U.FL).

The `antenna_driver` initializes these pins with `GPIO_MODE_INPUT_OUTPUT`, enabling runtime status readback via `gpio_get_level()`.

### Phase 5: Wi-Fi Layer 1 Foundation & Channel Lock
To prepare for mesh networking:
1. **NVS Storage**: Initialized non-volatile storage required by the Wi-Fi PHY layer.
2. **RAM Storage Policy**: Configured `esp_wifi_set_storage(WIFI_STORAGE_RAM)` to prevent unnecessary Flash memory writes during rapid mesh state adjustments.
3. **Channel Locking**: Forced STA mode onto Wi-Fi **Channel 6** (`TARGET_WIFI_CHANNEL`) using `esp_wifi_set_channel()`. Mesh nodes must stay on the same primary frequency channel to exchange frames without routing hops.
4. **Hardware Validation**: Extracted factory MAC address using `esp_read_mac(mac, ESP_MAC_WIFI_STA)` for unique node identification.

---

## 4. Hardware Verification & Diagnostic Loop

The application runs a continuous verification loop in `main.c`:
- **Button Test**: When the user presses the button on **D2 (GPIO 2)**, the active-low signal is detected, illuminating both **D0** and **D1** simultaneously and printing an event log.
- **Normal State**: When idle, **D0** and **D1** toggle in alternating phases every 500 ms (D0 ON / D1 OFF $\rightarrow$ D0 OFF / D1 ON).
- **Serial Output (115200 baud)**:
```text
I (xxx) STAGE1: =========================================
I (xxx) STAGE1: Active Antenna : ONBOARD PCB
I (xxx) STAGE1: STA MAC Address: 84:FC:E6:xx:xx:xx
I (xxx) STAGE1: Wi-Fi Channel  : 6
I (xxx) STAGE1: =========================================
```

---

## 5. Build Metrics & Binary Footprint

The build output verified with PlatformIO ESP-IDF v5.5.3:

| Metric | Utilized | Capacity | Percentage |
| :--- | :--- | :--- | :--- |
| **RAM (Internal SRAM)** | 36,244 Bytes | 327,680 Bytes | **11.1%** |
| **Flash Memory** | 822,792 Bytes | 1,048,576 Bytes (App partition) | **78.5%** |
| **Firmware Target** | `.pio/build/seeed_xiao_esp32c6/firmware.bin` | | Generated & Verified |

---

## 6. Next Steps for Stage 1B & Stage 2

1. **Stage 1B**:
   - Implement software debouncing or GPIO ISR (interrupt-driven) for the push button.
   - Introduce ESP-NOW / raw 802.11 packet transmission layer.
2. **Stage 2**:
   - Packet framing, sequence numbers, and node discovery protocol.
   - Dynamic antenna switching experiments to measure RSSI differences between PCB and U.FL paths.
3. **Stage 4**:
   - Integrate I2C bus on D4 (GPIO 22) and D5 (GPIO 23) for INA219 current and power profiling.

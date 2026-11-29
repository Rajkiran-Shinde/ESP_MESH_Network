# ESP32-C6 Mesh Network Project (V1.0)

A robust, low-power peer-to-peer mesh networking firmware developed for the **Seeed Studio XIAO ESP32-C6** using **ESP-IDF v5.5.3** on **PlatformIO**.

---

## 📚 Project Documentation

All project documentation, hardware specs, and API manuals are located in the [`DOCS/`](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/DOCS) folder:

### Phase 1: Point-to-Point & Multi-Node Identity
* 📖 **[Stage 1: Hardware Bring-Up & Layer 1](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/DOCS/Phase1/Stage1.md)**:
  Hardware bring-up, LED and RF switch drivers, tactile button sensing, and fixed-channel Wi-Fi setup.
* 🎙️ **[Stage 2: Peer-to-Peer ESP-NOW & Event-Driven Architecture](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/DOCS/Phase1/Stage2.md)**:
  Direct wireless messaging between two nodes, automatic discovery via beacons, remote button-triggered LED toggling, and explicit sequence-tracked ACKs.
* 🆔 **[Stage 3: Node Identity, Dynamic Discovery & Health Tracking](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/DOCS/Phase1/Stage3.md)**:
  Deterministic 32-bit FNV-1a Node IDs, mutex-protected multi-node table, duplicate ID collision detection, 10s node timeout tracking (ONLINE/OFFLINE), and periodic live console summary.

### Reference Manuals
* 🛠️ **[API Documentation](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/DOCS/API_DOCS.md)**:
  Comprehensive reference of all subsystem APIs, data structures, parameters, and code examples.
* 📌 **[Pin Configuration & Hardware Reference](file:///d:/RAJ/Mesh_Network/CODE/Mesh_Net_V1.0/DOCS/pinconfig.md)**:
  Single source of truth cheat sheet for all digital pins, SoC GPIO mappings, logic levels, and peripheral assignments.

---

## ⚡ Quick Pin Summary

| Board Pin | ESP32-C6 GPIO | Function | State / Logic | Macro |
| :---: | :---: | :--- | :--- | :--- |
| **D0** | `GPIO 0` | External LED 0 | Active-HIGH | `PIN_LED_0` |
| **D1** | `GPIO 1` | External LED 1 | Active-HIGH | `PIN_LED_1` |
| **D2** | `GPIO 2` | User Push Button | Active-LOW (Pull-Up) | `PIN_BTN` |
| **D4** | `GPIO 22` | I2C SDA (INA219) | 3.3V Open Drain | `PIN_I2C_SDA` |
| **D5** | `GPIO 23` | I2C SCL (INA219) | 3.3V Open Drain | `PIN_I2C_SCL` |
| *Internal* | `GPIO 3` | RF Switch Power Enable | Active-LOW | `PIN_RF_SWITCH_EN` |
| *Internal* | `GPIO 14` | RF Antenna Path Select | 0: PCB / 1: U.FL | `PIN_RF_ANT_SELECT` |

---

## 🚀 Building & Flashing

This project uses PlatformIO with the `espressif32` platform and `espidf` framework.

```bash
# Build the firmware
pio run

# Flash to board
pio run -t upload

# Open serial monitor (115200 baud)
pio run -t monitor
```

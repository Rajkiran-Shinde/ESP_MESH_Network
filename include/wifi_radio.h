#ifndef WIFI_RADIO_H
#define WIFI_RADIO_H

#include <stdint.h>
#include "esp_err.h"

/**
 * @brief Initializes NVS, network interface, default event loop, and starts Wi-Fi in Station mode on a fixed channel.
 * 
 * Configures storage in RAM to eliminate Flash memory wear.
 * 
 * @param channel Wi-Fi 2.4GHz primary channel (e.g. MESH_WIFI_CHANNEL = 6).
 * @return esp_err_t ESP_OK on success, or ESP-IDF error code on failure.
 */
esp_err_t wifi_radio_init(uint8_t channel);

/**
 * @brief Reads the hardware Station MAC address for this node.
 * 
 * @param mac_out Buffer of at least 6 bytes to receive the MAC address.
 * @return esp_err_t ESP_OK on success.
 */
esp_err_t wifi_radio_get_mac(uint8_t mac_out[6]);

#endif // WIFI_RADIO_H

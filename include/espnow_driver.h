#ifndef ESPNOW_DRIVER_H
#define ESPNOW_DRIVER_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "mesh_types.h"

/**
 * @brief Initializes the ESP-NOW protocol stack, allocates the RX queue,
 * registers callbacks, and configures the default broadcast peer.
 * 
 * @return esp_err_t ESP_OK on success, or ESP-IDF error code.
 */
esp_err_t espnow_driver_init(void);

/**
 * @brief Checks if a peer MAC address is registered in the ESP-NOW peer table
 * and registers it dynamically if not present.
 * 
 * @param mac 6-byte peer MAC address.
 * @return esp_err_t ESP_OK on success or if already registered.
 */
esp_err_t espnow_driver_ensure_peer(const uint8_t mac[6]);

/**
 * @brief Transmits a mesh packet via ESP-NOW.
 * Automatically verifies/registers the target peer before sending.
 * 
 * @param dst_mac 6-byte destination MAC address or broadcast MAC.
 * @param pkt Pointer to mesh packet to transmit.
 * @return esp_err_t ESP_OK on successful transmission request.
 */
esp_err_t espnow_driver_send(const uint8_t dst_mac[6], const mesh_packet_t *pkt);

/**
 * @brief Blocks the calling task until a validated mesh packet arrives in the RX queue.
 * 
 * @param out_item Pointer to receive the dequeued item (includes RSSI, src MAC, and packet).
 * @param ticks_to_wait Maximum FreeRTOS ticks to wait (e.g. portMAX_DELAY).
 * @return true if an item was received, false on timeout.
 */
bool espnow_driver_receive(rx_queue_item_t *out_item, TickType_t ticks_to_wait);

#endif // ESPNOW_DRIVER_H

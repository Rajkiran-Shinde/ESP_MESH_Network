#ifndef NODE_TABLE_H
#define NODE_TABLE_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "mesh_types.h"

/**
 * @brief Computes a deterministic 32-bit Node ID from a 6-byte MAC address using FNV-1a.
 * 
 * @param mac 6-byte Wi-Fi Station MAC address.
 * @return uint32_t Generated 32-bit Node ID (guaranteed non-zero, non-broadcast).
 */
uint32_t node_generate_id(const uint8_t mac[6]);

/**
 * @brief Initializes the node table, creates the synchronization mutex, and records the local identity.
 * 
 * @param local_mac 6-byte Wi-Fi Station MAC address of this board.
 * @return esp_err_t ESP_OK on success, or ESP-IDF error code.
 */
esp_err_t node_table_init(const uint8_t local_mac[6]);

/**
 * @brief Registers or updates a remote node entry upon receiving a packet.
 * 
 * Validates against duplicate Node IDs (self-collision or peer collision),
 * updates RSSI, packet counters, and timestamps, and transitions OFFLINE nodes back to ONLINE.
 * 
 * @param node_id 32-bit Node ID from packet header.
 * @param mac 6-byte sender MAC address.
 * @param rssi Signal strength in dBm.
 * @return esp_err_t ESP_OK on success, ESP_ERR_INVALID_STATE on duplicate collision, or ESP_ERR_NO_MEM if table is full.
 */
esp_err_t node_table_upsert(uint32_t node_id, const uint8_t mac[6], int8_t rssi);

/**
 * @brief Returns the 32-bit Node ID of this local device.
 */
uint32_t node_table_get_local_id(void);

/**
 * @brief Retrieves the 6-byte MAC address associated with a registered Node ID.
 * 
 * @param node_id Target 32-bit Node ID.
 * @param mac_out Buffer of at least 6 bytes to receive the MAC address.
 * @return true if the node was found in the table, false otherwise.
 */
bool node_table_lookup_mac(uint32_t node_id, uint8_t mac_out[6]);

/**
 * @brief Finds the first currently ONLINE neighbor node in the table.
 * 
 * Used by actuator/command tasks to dynamically target an active neighbor.
 * 
 * @param out_entry Output buffer to copy the node entry details into.
 * @return true if at least one online neighbor exists, false otherwise.
 */
bool node_table_get_first_online(node_entry_t *out_entry);

/**
 * @brief Evaluates node activity timestamps and marks nodes as OFFLINE if
 * no packets have been received within MESH_NODE_TIMEOUT_MS.
 */
void node_table_refresh_status(void);

/**
 * @brief Prints a cleanly formatted summary table of all registered nodes to the console.
 */
void node_table_print_summary(void);

#endif // NODE_TABLE_H

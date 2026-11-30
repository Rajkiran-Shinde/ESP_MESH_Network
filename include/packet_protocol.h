#ifndef PACKET_PROTOCOL_H
#define PACKET_PROTOCOL_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"
#include "mesh_types.h"

/**
 * @brief Generates the next monotonic sequence number in a thread-safe manner.
 * 
 * @return uint16_t Incremented sequence number.
 */
uint16_t packet_next_seq(void);

/**
 * @brief Constructs a mesh packet with magic byte, sequence number, and Node IDs.
 * 
 * Automatically populates src_id using node_table_get_local_id().
 * 
 * @param pkt Output packet buffer.
 * @param type Packet type (mesh_pkt_type_t).
 * @param dst_id Destination Node ID or MESH_BROADCAST_ID.
 * @param payload Pointer to application payload data (or NULL if payload_len == 0).
 * @param payload_len Length of application payload in bytes (<= MESH_MAX_PAYLOAD).
 * @return esp_err_t ESP_OK on success, or ESP_ERR_INVALID_ARG on failure.
 */
esp_err_t packet_build(mesh_packet_t *pkt, mesh_pkt_type_t type, uint32_t dst_id,
                       const void *payload, uint8_t payload_len);

/**
 * @brief Builds an explicit ACK packet referencing a received sequence number.
 * 
 * @param pkt Output packet buffer.
 * @param dst_id Destination Node ID to send ACK to.
 * @param acked_seq Sequence number being acknowledged.
 * @return esp_err_t ESP_OK on success.
 */
esp_err_t packet_build_ack(mesh_packet_t *pkt, uint32_t dst_id, uint16_t acked_seq);

/**
 * @brief Builds a command packet to remotely control an actuator/LED.
 * 
 * @param pkt Output packet buffer.
 * @param dst_id Destination Node ID or MESH_BROADCAST_ID.
 * @param cmd Command type (mesh_cmd_type_t).
 * @param target_led Target LED ID (0 for D0, 1 for D1).
 * @return esp_err_t ESP_OK on success.
 */
esp_err_t packet_build_cmd(mesh_packet_t *pkt, uint32_t dst_id, mesh_cmd_type_t cmd, uint8_t target_led);

/**
 * @brief Builds a link measurement probe packet carrying burst indexing and battery telemetry.
 * The probe payload's probe_cmd field may carry CMD_TOGGLE_BLUE_LED when the probe is a
 * button-triggered remote toggle request (Stage 5).
 * 
 * @param pkt Output packet buffer.
 * @param dst_id Destination Node ID or MESH_BROADCAST_ID.
 * @param probe_data Pointer to probe payload struct.
 * @return esp_err_t ESP_OK on success.
 */
esp_err_t packet_build_probe(mesh_packet_t *pkt, uint32_t dst_id, const probe_payload_t *probe_data);

/**
 * @brief Builds a link measurement probe response packet.
 * 
 * @param pkt Output packet buffer.
 * @param dst_id Destination Node ID to send response to.
 * @param ack_data Pointer to probe ACK payload struct.
 * @return esp_err_t ESP_OK on success.
 */
esp_err_t packet_build_probe_ack(mesh_packet_t *pkt, uint32_t dst_id, const probe_ack_payload_t *ack_data);

/**
 * @brief Validates raw bytes received from the radio.
 * 
 * Checks magic byte, minimum header length, advertised payload length,
 * and destination filtering (accepts packets destined to MESH_BROADCAST_ID or local Node ID).
 * 
 * @param data Raw byte array received.
 * @param len Length of data in bytes.
 * @param out_pkt Pointer to received mesh_packet_t structure if valid.
 * @return true if packet matches protocol specifications and is addressed to this node, false otherwise.
 */
bool packet_validate(const uint8_t *data, int len, const mesh_packet_t **out_pkt);

/**
 * @brief Calculates the exact wire length of a mesh packet.
 * 
 * @param pkt Pointer to mesh packet.
 * @return size_t Total bytes to transmit over ESP-NOW.
 */
size_t packet_wire_len(const mesh_packet_t *pkt);

#endif // PACKET_PROTOCOL_H

#ifndef LINK_METRICS_H
#define LINK_METRICS_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "mesh_types.h"

/**
 * @brief Initializes the thread-safe link metrics subsystem and internal tracking tables.
 * 
 * @return esp_err_t ESP_OK on success.
 */
esp_err_t link_metrics_init(void);

/**
 * @brief Updates the instantaneous and Exponential Moving Average (EMA) smoothed RSSI for a peer.
 * 
 * @param peer_id 32-bit Node ID of the peer.
 * @param rssi Observed packet RSSI in dBm.
 */
void link_metrics_record_rx_rssi(uint32_t peer_id, int8_t rssi);

/**
 * @brief Records the transmission timestamp of an outgoing probe packet to measure round-trip time.
 * 
 * @param peer_id Destination Node ID.
 * @param seq_num Packet sequence number.
 */
void link_metrics_record_probe_tx(uint32_t peer_id, uint16_t seq_num);

/**
 * @brief Processes an incoming probe from a neighbor, updates receipt counters, and returns forward PDR (d_f).
 * The probe's sequence number is recorded into the peer's sliding forward-PDR window
 * (see link_metrics_record_rx_seq()), so PDR_F reflects missed packets and silence decay.
 * 
 * @param sender_id Originating Node ID.
 * @param seq_num Sequence number of received probe.
 * @param rssi Observed RSSI in dBm.
 * @return float Computed Forward Packet Delivery Ratio (d_f) in the range [0.0, 1.0].
 */
float link_metrics_on_probe_rx(uint32_t sender_id, uint16_t seq_num, int8_t rssi);

/** @brief Records a received packet's sequence number and updates the peer's sliding forward-PDR
 * window: 1 received entry plus (gap - 1) missed entries, where
 * gap = (uint16_t)(rx_seq - last_rx_seq). Call for every valid inbound packet (HELLO/DATA/CMD/ACK);
 * PROBE packets are tracked internally by link_metrics_on_probe_rx().
 *
 * @param peer_id 32-bit Node ID of the sender.
 * @param seq_num Sequence number from the received packet header.
 */
void link_metrics_record_rx_seq(uint32_t peer_id, uint16_t seq_num);

/** @brief Periodic maintenance, called from the housekeeping/aging timer.
 * For peers silent longer than MESH_HELLO_INTERVAL_MS, missed beacon intervals are
 * shifted into the sliding window as losses (0) so PDR_F decays toward 0.0% and ETX
 * is refreshed toward MESH_ETX_INF instead of freezing at the last value.
 */
void link_metrics_maintenance(void);

/** @brief Invalidates all link metrics for a peer when the node table transitions it to OFFLINE.
 *
 * PDR_F = 0.0f, PDR_R = 0.0f, ETX = MESH_ETX_INF, RTT stats = 0, and the sliding
 * window / sequence state are cleared so recovery starts from fresh packets only
 * (no stale metrics are reused after a single stray beacon).
 *
 * @param peer_id Target Node ID.
 */
void link_metrics_invalidate_peer(uint32_t peer_id);

/**
 * @brief Processes a received probe acknowledgement, completes RTT measurement, and calculates bidirectional ETX.
 * 
 * @param peer_id Originating Node ID that echoed our probe.
 * @param ack_data Payload containing echoed sequence number, remote RSSI, and remote forward PDR.
 * @param local_rx_rssi Local RSSI at which this ACK was received.
 */
void link_metrics_on_probe_ack_rx(uint32_t peer_id, const probe_ack_payload_t *ack_data, int8_t local_rx_rssi);

/**
 * @brief Clears probe statistics for a specific peer before initiating a fresh measurement run.
 * 
 * @param peer_id Target Node ID.
 */
void link_metrics_reset_peer(uint32_t peer_id);

/**
 * @brief Retrieves a copy of the current link metrics for a given peer.
 * 
 * @param peer_id Target Node ID.
 * @param out_metrics Destination pointer.
 * @return true if peer was found, false otherwise.
 */
bool link_metrics_get(uint32_t peer_id, link_metrics_t *out_metrics);

/**
 * @brief Outputs a cleanly formatted link metrics and ETX report to the console.
 */
void link_metrics_print_report(void);

#endif // LINK_METRICS_H

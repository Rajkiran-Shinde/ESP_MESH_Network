#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

#include "config.h"
#include "mesh_types.h"
#include "pin_config.h"
#include "led_driver.h"
#include "antenna_driver.h"
#include "button_driver.h"
#include "wifi_radio.h"
#include "espnow_driver.h"
#include "packet_protocol.h"
#include "node_table.h"

static const char *TAG = "MESH_MAIN";

/**
 * @brief Task 1: Dedicated Radio Receive Task
 * Blocks on the ESP-NOW RX queue. Continuously registers/updates neighbor identity,
 * processes remote commands, and returns explicit acknowledgements.
 */
static void radio_rx_task(void *pvParameters)
{
    ESP_LOGI(TAG, "radio_rx_task started (Priority 5)");
    rx_queue_item_t item;

    while (1) {
        // Non-polling: Blocks indefinitely until an incoming packet arrives from the ISR/callback
        if (espnow_driver_receive(&item, portMAX_DELAY)) {
            const mesh_packet_t *pkt = &item.packet;

            // Update node identity, RSSI, and last-seen activity in the neighbor table
            node_table_upsert(pkt->src_id, item.src_mac, item.rssi);

            switch (pkt->type) {
                case PKT_TYPE_HELLO: {
                    ESP_LOGI(TAG, "[HELLO RX] seq=%u from Node 0x%08lX (MAC=%02X:%02X:%02X:%02X:%02X:%02X, RSSI: %d dBm)",
                             pkt->seq_num,
                             (unsigned long)pkt->src_id,
                             item.src_mac[0], item.src_mac[1], item.src_mac[2],
                             item.src_mac[3], item.src_mac[4], item.src_mac[5],
                             item.rssi);
                    break;
                }

                case PKT_TYPE_CMD: {
                    ESP_LOGI(TAG, "[CMD RX] seq=%u from Node 0x%08lX (RSSI: %d dBm)",
                             pkt->seq_num,
                             (unsigned long)pkt->src_id,
                             item.rssi);

                    // Execute remote command
                    if (pkt->payload_len >= sizeof(mesh_cmd_payload_t)) {
                        const mesh_cmd_payload_t *cmd = (const mesh_cmd_payload_t *)pkt->payload;
                        if (cmd->cmd_type == CMD_TOGGLE_LED) {
                            led_id_t target = (cmd->target_led == 0) ? LED_ID_0 : LED_ID_1;
                            led_toggle(target);
                            ESP_LOGI(TAG, "[CMD EXEC] Toggled LED_%d successfully", cmd->target_led);
                        }
                    }

                    // Send back explicit ACK echoing the received sequence number to the sender Node ID
                    mesh_packet_t ack_pkt;
                    if (packet_build_ack(&ack_pkt, pkt->src_id, pkt->seq_num) == ESP_OK) {
                        espnow_driver_send(item.src_mac, &ack_pkt);
                        ESP_LOGI(TAG, "[ACK TX] Sent ACK for seq=%u to Node 0x%08lX",
                                 pkt->seq_num,
                                 (unsigned long)pkt->src_id);
                    }
                    break;
                }

                case PKT_TYPE_DATA: {
                    ESP_LOGI(TAG, "[DATA RX] seq=%u from Node 0x%08lX (RSSI: %d dBm, Len: %u)",
                             pkt->seq_num,
                             (unsigned long)pkt->src_id,
                             item.rssi, pkt->payload_len);

                    // Send back explicit ACK
                    mesh_packet_t ack_pkt;
                    if (packet_build_ack(&ack_pkt, pkt->src_id, pkt->seq_num) == ESP_OK) {
                        espnow_driver_send(item.src_mac, &ack_pkt);
                        ESP_LOGI(TAG, "[ACK TX] Sent ACK for seq=%u to Node 0x%08lX",
                                 pkt->seq_num,
                                 (unsigned long)pkt->src_id);
                    }
                    break;
                }

                case PKT_TYPE_ACK: {
                    uint16_t acked_seq = 0;
                    if (pkt->payload_len >= sizeof(uint16_t)) {
                        memcpy(&acked_seq, pkt->payload, sizeof(uint16_t));
                    }
                    ESP_LOGI(TAG, "[ACK RX] seq=%u (Acked Seq: %u) from Node 0x%08lX (RSSI: %d dBm)",
                             pkt->seq_num, acked_seq,
                             (unsigned long)pkt->src_id,
                             item.rssi);
                    break;
                }

                default:
                    ESP_LOGW(TAG, "Unknown packet type 0x%02X from Node 0x%08lX",
                             pkt->type, (unsigned long)pkt->src_id);
                    break;
            }
        }
    }
}

/**
 * @brief Task 2: Beacon Heartbeat & Discovery Task
 * Periodically broadcasts HELLO beacons containing the local Node ID and pulses LED_0 as a heartbeat.
 */
static void beacon_task(void *pvParameters)
{
    ESP_LOGI(TAG, "beacon_task started (Interval: %d ms, Priority 3)", MESH_HELLO_INTERVAL_MS);
    const uint8_t broadcast_mac[6] = MESH_BROADCAST_MAC;
    mesh_packet_t hello_pkt;

    while (1) {
        // Construct and transmit broadcast discovery beacon
        if (packet_build(&hello_pkt, PKT_TYPE_HELLO, MESH_BROADCAST_ID, NULL, 0) == ESP_OK) {
            espnow_driver_send(broadcast_mac, &hello_pkt);
            ESP_LOGI(TAG, "[BEACON TX] Broadcast HELLO seq=%u from Local Node 0x%08lX",
                     hello_pkt.seq_num,
                     (unsigned long)node_table_get_local_id());
        }

        // Pulse LED_ID_0 briefly to indicate node active heartbeat
        led_set(LED_ID_0, true);
        vTaskDelay(pdMS_TO_TICKS(MESH_BEACON_PULSE_MS));
        led_set(LED_ID_0, false);

        // Sleep until next beacon cycle
        vTaskDelay(pdMS_TO_TICKS(MESH_HELLO_INTERVAL_MS - MESH_BEACON_PULSE_MS));
    }
}

/**
 * @brief Task 3: Interrupt-Driven Button Actuator Task
 * Event-driven with zero polling: blocks on button_wait_for_press(portMAX_DELAY).
 * Targets the first available online peer in the node table (or falls back to broadcast).
 */
static void button_task(void *pvParameters)
{
    ESP_LOGI(TAG, "button_task started (Interrupt-driven, Priority 4)");
    mesh_packet_t cmd_pkt;
    const uint8_t broadcast_mac[6] = MESH_BROADCAST_MAC;
    node_entry_t peer;

    while (1) {
        // Block indefinitely until physical button press is detected & debounced
        if (button_wait_for_press(portMAX_DELAY)) {
            bool has_peer = node_table_get_first_online(&peer);

            if (has_peer) {
                // Unicast target to the first active neighbor
                if (packet_build_cmd(&cmd_pkt, peer.node_id, CMD_TOGGLE_LED, 1) == ESP_OK) {
                    espnow_driver_send(peer.mac, &cmd_pkt);
                    ESP_LOGI(TAG, "[BTN PRESSED] Sent CMD (Toggle LED1) seq=%u to UNICAST Node 0x%08lX (MAC=%02X:%02X:%02X:%02X:%02X:%02X)",
                             cmd_pkt.seq_num,
                             (unsigned long)peer.node_id,
                             peer.mac[0], peer.mac[1], peer.mac[2],
                             peer.mac[3], peer.mac[4], peer.mac[5]);
                }
            } else {
                // No online peer yet: broadcast command
                if (packet_build_cmd(&cmd_pkt, MESH_BROADCAST_ID, CMD_TOGGLE_LED, 1) == ESP_OK) {
                    espnow_driver_send(broadcast_mac, &cmd_pkt);
                    ESP_LOGI(TAG, "[BTN PRESSED] Sent CMD (Toggle LED1) seq=%u to BROADCAST (no peer online yet)",
                             cmd_pkt.seq_num);
                }
            }
        }
    }
}

/**
 * @brief Task 4: Node Table Housekeeping & Summary Task
 * Runs every MESH_STATUS_CHECK_MS (2s) to transition inactive nodes to OFFLINE,
 * and prints a formatted summary table every ~6 seconds.
 */
static void housekeeping_task(void *pvParameters)
{
    ESP_LOGI(TAG, "housekeeping_task started (Priority 2, Check: %d ms)", MESH_STATUS_CHECK_MS);
    uint32_t iteration = 0;

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(MESH_STATUS_CHECK_MS));

        // 1. Evaluate node timeouts (mark nodes >10s inactive as OFFLINE)
        node_table_refresh_status();

        // 2. Print formatted node table summary every ~6 seconds (every 3 iterations)
        if (++iteration % 3 == 0) {
            node_table_print_summary();
        }
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "==================================================");
    ESP_LOGI(TAG, " MeshNet V1.0 - Stage 3: Node Identity Table      ");
    ESP_LOGI(TAG, " Seeed XIAO ESP32-C6 | FNV-1a Hash & Mutex Safe   ");
    ESP_LOGI(TAG, "==================================================");

    // 1. Initialize hardware drivers
    led_driver_init();
    ESP_ERROR_CHECK(antenna_driver_init(ANTENNA_ONBOARD_PCB));
    ESP_ERROR_CHECK(button_driver_init());

    // 2. Initialize Wi-Fi radio on fixed channel
    ESP_ERROR_CHECK(wifi_radio_init(MESH_WIFI_CHANNEL));

    // 3. Retrieve local MAC and initialize Node Identity Table
    uint8_t my_mac[6] = {0};
    wifi_radio_get_mac(my_mac);
    ESP_ERROR_CHECK(node_table_init(my_mac));

    // 4. Initialize ESP-NOW driver & broadcast peer
    ESP_ERROR_CHECK(espnow_driver_init());

    // 5. Print diagnostic banner
    uint32_t my_id = node_table_get_local_id();
    mesh_antenna_t ant = antenna_get_active();

    ESP_LOGI(TAG, "Local Node ID   : 0x%08lX", (unsigned long)my_id);
    ESP_LOGI(TAG, "Node STA MAC    : %02X:%02X:%02X:%02X:%02X:%02X",
             my_mac[0], my_mac[1], my_mac[2], my_mac[3], my_mac[4], my_mac[5]);
    ESP_LOGI(TAG, "Wi-Fi Channel   : %u", MESH_WIFI_CHANNEL);
    ESP_LOGI(TAG, "Active Antenna  : %s", (ant == ANTENNA_ONBOARD_PCB) ? "ONBOARD CERAMIC" : "EXTERNAL U.FL");
    ESP_LOGI(TAG, "==================================================");

    // 6. Spawn non-blocking, event-driven FreeRTOS tasks
    xTaskCreate(radio_rx_task,       "radio_rx",     4096, NULL, 5, NULL);
    xTaskCreate(beacon_task,         "beacon",       3072, NULL, 3, NULL);
    xTaskCreate(button_task,         "button",       3072, NULL, 4, NULL);
    xTaskCreate(housekeeping_task,   "housekeeping", 3072, NULL, 2, NULL);

    ESP_LOGI(TAG, "All Stage 3 tasks spawned successfully. System ready.");
}

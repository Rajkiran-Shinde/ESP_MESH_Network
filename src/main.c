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

static const char *TAG = "MESH_MAIN";

// Thread-safe peer caching
static portMUX_TYPE s_peer_mux = portMUX_INITIALIZER_UNLOCKED;
static uint8_t s_last_peer_mac[6] = {0};
static bool s_has_peer = false;

static void cache_peer_mac(const uint8_t mac[6])
{
    portENTER_CRITICAL(&s_peer_mux);
    memcpy(s_last_peer_mac, mac, 6);
    s_has_peer = true;
    portEXIT_CRITICAL(&s_peer_mux);
}

static bool get_cached_peer_mac(uint8_t mac_out[6])
{
    portENTER_CRITICAL(&s_peer_mux);
    bool available = s_has_peer;
    if (available && mac_out != NULL) {
        memcpy(mac_out, s_last_peer_mac, 6);
    }
    portEXIT_CRITICAL(&s_peer_mux);
    return available;
}

/**
 * @brief Task 1: Dedicated Radio Receive Task
 * Blocks on the ESP-NOW RX queue. Handles packet dispatch, dynamic peer registration,
 * actuator commands, and explicit ACK responses.
 */
static void radio_rx_task(void *pvParameters)
{
    ESP_LOGI(TAG, "radio_rx_task started (Priority 5)");
    rx_queue_item_t item;

    while (1) {
        // Non-polling: Blocks indefinitely until an incoming packet arrives from the ISR/callback
        if (espnow_driver_receive(&item, portMAX_DELAY)) {
            const mesh_packet_t *pkt = &item.packet;
            
            // Cache active peer for unicast replies and future unicast commands
            cache_peer_mac(item.src_mac);

            switch (pkt->type) {
                case PKT_TYPE_HELLO: {
                    ESP_LOGI(TAG, "[HELLO RX] seq=%u from %02X:%02X:%02X:%02X:%02X:%02X (RSSI: %d dBm)",
                             pkt->seq_num,
                             item.src_mac[0], item.src_mac[1], item.src_mac[2],
                             item.src_mac[3], item.src_mac[4], item.src_mac[5],
                             item.rssi);
                    break;
                }

                case PKT_TYPE_CMD: {
                    ESP_LOGI(TAG, "[CMD RX] seq=%u from %02X:%02X:%02X:%02X:%02X:%02X (RSSI: %d dBm)",
                             pkt->seq_num,
                             item.src_mac[0], item.src_mac[1], item.src_mac[2],
                             item.src_mac[3], item.src_mac[4], item.src_mac[5],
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

                    // Send back explicit ACK echoing the received sequence number
                    mesh_packet_t ack_pkt;
                    if (packet_build_ack(&ack_pkt, item.src_mac, pkt->seq_num) == ESP_OK) {
                        espnow_driver_send(item.src_mac, &ack_pkt);
                        ESP_LOGI(TAG, "[ACK TX] Sent ACK for seq=%u to %02X:%02X:%02X:%02X:%02X:%02X",
                                 pkt->seq_num,
                                 item.src_mac[0], item.src_mac[1], item.src_mac[2],
                                 item.src_mac[3], item.src_mac[4], item.src_mac[5]);
                    }
                    break;
                }

                case PKT_TYPE_DATA: {
                    ESP_LOGI(TAG, "[DATA RX] seq=%u from %02X:%02X:%02X:%02X:%02X:%02X (RSSI: %d dBm, Len: %u)",
                             pkt->seq_num,
                             item.src_mac[0], item.src_mac[1], item.src_mac[2],
                             item.src_mac[3], item.src_mac[4], item.src_mac[5],
                             item.rssi, pkt->payload_len);

                    // Send back explicit ACK
                    mesh_packet_t ack_pkt;
                    if (packet_build_ack(&ack_pkt, item.src_mac, pkt->seq_num) == ESP_OK) {
                        espnow_driver_send(item.src_mac, &ack_pkt);
                        ESP_LOGI(TAG, "[ACK TX] Sent ACK for seq=%u to %02X:%02X:%02X:%02X:%02X:%02X",
                                 pkt->seq_num,
                                 item.src_mac[0], item.src_mac[1], item.src_mac[2],
                                 item.src_mac[3], item.src_mac[4], item.src_mac[5]);
                    }
                    break;
                }

                case PKT_TYPE_ACK: {
                    uint16_t acked_seq = 0;
                    if (pkt->payload_len >= sizeof(uint16_t)) {
                        memcpy(&acked_seq, pkt->payload, sizeof(uint16_t));
                    }
                    ESP_LOGI(TAG, "[ACK RX] seq=%u (Acked Seq: %u) from %02X:%02X:%02X:%02X:%02X:%02X (RSSI: %d dBm)",
                             pkt->seq_num, acked_seq,
                             item.src_mac[0], item.src_mac[1], item.src_mac[2],
                             item.src_mac[3], item.src_mac[4], item.src_mac[5],
                             item.rssi);
                    break;
                }

                default:
                    ESP_LOGW(TAG, "Unknown packet type 0x%02X from %02X:%02X:%02X:%02X:%02X:%02X",
                             pkt->type,
                             item.src_mac[0], item.src_mac[1], item.src_mac[2],
                             item.src_mac[3], item.src_mac[4], item.src_mac[5]);
                    break;
            }
        }
    }
}

/**
 * @brief Task 2: Beacon Heartbeat & Discovery Task
 * Periodically broadcasts HELLO beacons to discover adjacent nodes and pulses LED_0 as a heartbeat.
 */
static void beacon_task(void *pvParameters)
{
    ESP_LOGI(TAG, "beacon_task started (Interval: %d ms, Priority 3)", MESH_HELLO_INTERVAL_MS);
    const uint8_t broadcast_mac[6] = MESH_BROADCAST_MAC;
    mesh_packet_t hello_pkt;

    while (1) {
        // Construct and transmit broadcast discovery beacon
        if (packet_build(&hello_pkt, PKT_TYPE_HELLO, broadcast_mac, NULL, 0) == ESP_OK) {
            espnow_driver_send(broadcast_mac, &hello_pkt);
            ESP_LOGI(TAG, "[BEACON TX] Broadcast HELLO seq=%u", hello_pkt.seq_num);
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
 * Transmits a unicast CMD packet to the last discovered peer to toggle remote LED_1.
 */
static void button_task(void *pvParameters)
{
    ESP_LOGI(TAG, "button_task started (Interrupt-driven, Priority 4)");
    mesh_packet_t cmd_pkt;
    const uint8_t broadcast_mac[6] = MESH_BROADCAST_MAC;
    uint8_t target_mac[6];

    while (1) {
        // Block indefinitely until physical button press is detected & debounced
        if (button_wait_for_press(portMAX_DELAY)) {
            bool has_peer = get_cached_peer_mac(target_mac);
            const uint8_t *dest = has_peer ? target_mac : broadcast_mac;

            // Target remote LED 1 (D1)
            if (packet_build_cmd(&cmd_pkt, dest, CMD_TOGGLE_LED, 1) == ESP_OK) {
                espnow_driver_send(dest, &cmd_pkt);

                if (has_peer) {
                    ESP_LOGI(TAG, "[BTN PRESSED] Sent CMD (Toggle LED1) seq=%u to UNICAST %02X:%02X:%02X:%02X:%02X:%02X",
                             cmd_pkt.seq_num,
                             dest[0], dest[1], dest[2], dest[3], dest[4], dest[5]);
                } else {
                    ESP_LOGI(TAG, "[BTN PRESSED] Sent CMD (Toggle LED1) seq=%u to BROADCAST (no peer discovered yet)",
                             cmd_pkt.seq_num);
                }
            }
        }
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "==================================================");
    ESP_LOGI(TAG, " MeshNet V1.0 - Stage 2: Peer-to-Peer ESP-NOW     ");
    ESP_LOGI(TAG, " Seeed XIAO ESP32-C6 | Event-Driven Architecture  ");
    ESP_LOGI(TAG, "==================================================");

    // 1. Initialize hardware drivers
    led_driver_init();
    ESP_ERROR_CHECK(antenna_driver_init(ANTENNA_ONBOARD_PCB));
    ESP_ERROR_CHECK(button_driver_init());

    // 2. Initialize Wi-Fi radio on fixed channel
    ESP_ERROR_CHECK(wifi_radio_init(MESH_WIFI_CHANNEL));

    // 3. Initialize ESP-NOW driver & broadcast peer
    ESP_ERROR_CHECK(espnow_driver_init());

    // 4. Print diagnostic banner
    uint8_t my_mac[6] = {0};
    wifi_radio_get_mac(my_mac);
    mesh_antenna_t ant = antenna_get_active();

    ESP_LOGI(TAG, "Node STA MAC    : %02X:%02X:%02X:%02X:%02X:%02X",
             my_mac[0], my_mac[1], my_mac[2], my_mac[3], my_mac[4], my_mac[5]);
    ESP_LOGI(TAG, "Wi-Fi Channel   : %u", MESH_WIFI_CHANNEL);
    ESP_LOGI(TAG, "Active Antenna  : %s", (ant == ANTENNA_ONBOARD_PCB) ? "ONBOARD CERAMIC" : "EXTERNAL U.FL");
    ESP_LOGI(TAG, "==================================================");

    // 5. Spawn non-blocking, event-driven FreeRTOS tasks
    xTaskCreate(radio_rx_task, "radio_rx", 4096, NULL, 5, NULL);
    xTaskCreate(beacon_task,   "beacon",   3072, NULL, 3, NULL);
    xTaskCreate(button_task,   "button",   3072, NULL, 4, NULL);

    ESP_LOGI(TAG, "All Stage 2 tasks spawned successfully. System ready.");
}

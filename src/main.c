#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "driver/gpio.h"

#include "config.h"
#include "mesh_types.h"
#include "pin_config.h"
#include "led_driver.h"
#include "antenna_driver.h"
#include "button_driver.h"
#include "ina219_driver.h"
#include "wifi_radio.h"
#include "espnow_driver.h"
#include "esp_now.h"
#include "esp_wifi.h"
#include "packet_protocol.h"
#include "node_table.h"
#include "link_metrics.h"

static const char *TAG = "MESH_MAIN";

/**
 * @brief Task 1: Dedicated Radio Receive Task
 * Blocks on the ESP-NOW RX queue. Continuously updates neighbor identity,
 * processes remote commands, and handles probe/probe-ACK measurement exchanges.
 */
static void radio_rx_task(void *pvParameters)
{
    ESP_LOGI(TAG, "radio_rx_task started (Priority 5)");
    rx_queue_item_t item;

    while (1) {
        // Non-polling: Blocks indefinitely until an incoming packet arrives from the callback
        if (espnow_driver_receive(&item, portMAX_DELAY)) {
            const mesh_packet_t *pkt = &item.packet;

            // Update node identity table and link RSSI tracking on every valid frame
            node_table_upsert(pkt->src_id, item.src_mac, item.rssi);
            link_metrics_record_rx_rssi(pkt->src_id, item.rssi);

            // Track forward PDR via the sliding sequence window for every valid inbound
            // packet (HELLO/DATA/CMD/ACK). PROBE packets track their own sequence inside
            // link_metrics_on_probe_rx() to avoid double counting.
            if (pkt->type != PKT_TYPE_PROBE) {
                link_metrics_record_rx_seq(pkt->src_id, pkt->seq_num);
            }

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

                    // Send back explicit ACK echoing sequence number
                    mesh_packet_t ack_pkt;
                    if (packet_build_ack(&ack_pkt, pkt->src_id, pkt->seq_num) == ESP_OK) {
                        espnow_driver_send(item.src_mac, &ack_pkt);
                        ESP_LOGI(TAG, "[ACK TX] Sent ACK for seq=%u to Node 0x%08lX",
                                 pkt->seq_num, (unsigned long)pkt->src_id);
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
                                 pkt->seq_num, (unsigned long)pkt->src_id);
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

                case PKT_TYPE_PROBE: {
                    // Remote command carried inside the probe payload (Stage 5):
                    // CMD_TOGGLE_BLUE_LED -> toggle the onboard BLUE LED (LED_ID_1 / D1), then ACK as usual.
                    if (pkt->payload_len >= (uint8_t)(offsetof(probe_payload_t, probe_cmd) + 1)) {
                        const probe_payload_t *probe_rx = (const probe_payload_t *)pkt->payload;
                        if (probe_rx->probe_cmd == CMD_TOGGLE_BLUE_LED) {
                            led_toggle(LED_ID_1);
                            ESP_LOGI(TAG, "[PROBE RX] CMD_TOGGLE_BLUE_LED received -> toggled onboard BLUE LED (LED_ID_1)");
                        }
                    }

                    // 1. Process received probe and calculate forward PDR (d_f)
                    float forward_pdr = link_metrics_on_probe_rx(pkt->src_id, pkt->seq_num, item.rssi);

                    // 2. Read local power telemetry to piggyback on the probe response
                    battery_telemetry_t bat;
                    ina219_read(&bat);

                    // 3. Construct probe acknowledgement payload
                    probe_ack_payload_t ack_payload = {
                        .echoed_seq_num = pkt->seq_num,
                        .rx_rssi_at_peer = item.rssi,
                        .peer_forward_pdr = forward_pdr,
                        .peer_bus_voltage_mv = (uint16_t)(bat.bus_voltage_v * 1000.0f),
                        .peer_current_ma = (int16_t)bat.current_ma
                    };

                    // 4. Send back PROBE_ACK
                    mesh_packet_t probe_ack_pkt;
                    if (packet_build_probe_ack(&probe_ack_pkt, pkt->src_id, &ack_payload) == ESP_OK) {
                        espnow_driver_send(item.src_mac, &probe_ack_pkt);
                        ESP_LOGI(TAG, "[PROBE RX] seq=%u from Node 0x%08lX (RSSI: %d dBm, PDR_F: %.1f%%) -> Sent PROBE_ACK",
                                 pkt->seq_num, (unsigned long)pkt->src_id, item.rssi, forward_pdr * 100.0f);
                    }
                    break;
                }

                case PKT_TYPE_PROBE_ACK: {
                    if (pkt->payload_len >= sizeof(probe_ack_payload_t)) {
                        const probe_ack_payload_t *ack_data = (const probe_ack_payload_t *)pkt->payload;
                        link_metrics_on_probe_ack_rx(pkt->src_id, ack_data, item.rssi);

                        link_metrics_t m;
                        if (link_metrics_get(pkt->src_id, &m)) {
                            ESP_LOGI(TAG, "[PROBE_ACK RX] seq=%u from Node 0x%08lX | RTT: %lu us (avg: %.1f) | Local RSSI: %d dBm | Peer RSSI: %d dBm | PDR_F: %.1f%% | PDR_R: %.1f%% | ETX: %.2f",
                                     pkt->seq_num,
                                     (unsigned long)pkt->src_id,
                                     (unsigned long)m.last_rtt_us,
                                     m.avg_rtt_us,
                                     item.rssi,
                                     ack_data->rx_rssi_at_peer,
                                     m.forward_pdr * 100.0f,
                                     m.reverse_pdr * 100.0f,
                                     m.etx);
                        }
                    }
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
 * Periodically broadcasts HELLO discovery beacons and pulses LED_1 (BLUE) as a heartbeat.
 */
static void beacon_task(void *pvParameters)
{
    ESP_LOGI(TAG, "beacon_task started (Interval: %d ms, Priority 3)", MESH_HELLO_INTERVAL_MS);
    const uint8_t broadcast_mac[6] = MESH_BROADCAST_MAC;
    mesh_packet_t hello_pkt;

    while (1) {
        if (packet_build(&hello_pkt, PKT_TYPE_HELLO, MESH_BROADCAST_ID, NULL, 0) == ESP_OK) {
            espnow_driver_send(broadcast_mac, &hello_pkt);
            ESP_LOGI(TAG, "[BEACON TX] Broadcast HELLO seq=%u from Node 0x%08lX",
                     hello_pkt.seq_num,
                     (unsigned long)node_table_get_local_id());
        }

        // Pulse LED_ID_1 (BLUE) briefly to indicate node active heartbeat
        led_set(LED_ID_1, true);
        vTaskDelay(pdMS_TO_TICKS(MESH_BEACON_PULSE_MS));
        led_set(LED_ID_1, false);

        vTaskDelay(pdMS_TO_TICKS(MESH_HELLO_INTERVAL_MS - MESH_BEACON_PULSE_MS));
    }
}

/**
 * @brief Task 3: Interrupt-Driven Button & Measurement Probe Burst Task
 * Event-driven with zero polling: blocks on button_wait_for_press(portMAX_DELAY).
 * When pressed, dispatches a non-blocking 20-packet probe burst (50ms interval)
 * to measure RTT, PDR, ETX, and RSSI live.
 */
static void button_task(void *pvParameters)
{
    ESP_LOGI(TAG, "button_task started (Interrupt-driven, Priority 4)");
    node_entry_t peer;
    mesh_packet_t probe_pkt;

    while (1) {
        button_event_t evt = BUTTON_EVENT_SHORT_PRESS;

        // Block indefinitely until physical button press is detected, debounced,
        // and classified as SHORT_PRESS or LONG_HOLD.
        if (!button_wait_for_event(portMAX_DELAY, &evt)) {
            continue;
        }

        if (evt == BUTTON_EVENT_LONG_HOLD) {
            // ---- Enter Deep Sleep ----
            ESP_LOGW(TAG, "[BTN LONG HOLD] Entering Deep Sleep. Wake on D2 (hold %d ms).",
                     MESH_BTN_LONG_HOLD_MS);

            // Stop mesh/ESP-NOW/Wi-Fi before sleep. esp_deep_sleep_start() never
            // returns (chip resets on wake), so all FreeRTOS tasks are terminated.
            esp_now_deinit();
            esp_wifi_stop();

            // Indicate entering Deep Sleep by pulsing Green LED (D0) 6 times
            for (uint8_t i = 0; i < 6; i++) {
                led_set(LED_ID_0, true);
                vTaskDelay(pdMS_TO_TICKS(25));
                led_set(LED_ID_0, false);
                vTaskDelay(pdMS_TO_TICKS(25));
            }

            // Wait for button release so it does not immediately re-trigger wakeup
            while (gpio_get_level(PIN_BTN) == 0) {
                vTaskDelay(pdMS_TO_TICKS(10));
            }
            vTaskDelay(pdMS_TO_TICKS(MESH_BTN_DEBOUNCE_MS));

            // Hold D0 (Green LED) low during Deep Sleep
            led_set(LED_ID_0, false);
            gpio_hold_en(PIN_LED_0);

            // Enable GPIO wakeup on D2 (active-LOW button)
            esp_deep_sleep_enable_gpio_wakeup(BIT(PIN_BTN), ESP_GPIO_WAKEUP_GPIO_LOW);

            ESP_LOGI(TAG, "Deep Sleep enabled. Calling esp_deep_sleep_start()...");
            esp_deep_sleep_start(); // Never returns

            // Unreachable
            continue;
        }

        // ---- Short press: normal probe burst ----
        bool has_peer = node_table_get_first_online(&peer);

        if (has_peer) {
            ESP_LOGI(TAG, "[BTN PRESSED] Starting %d-packet measurement probe burst to Node 0x%08lX (probe #1 carries CMD_TOGGLE_BLUE_LED -> remote BLUE LED toggle)...",
                     MESH_PROBE_BURST_COUNT, (unsigned long)peer.node_id);

            // Sample local telemetry
            battery_telemetry_t bat;
            ina219_read(&bat);

            uint32_t batch_id = (uint32_t)(esp_timer_get_time() & 0xFFFFFFFF);
            link_metrics_reset_peer(peer.node_id);

            for (uint16_t i = 1; i <= MESH_PROBE_BURST_COUNT; i++) {
                probe_payload_t probe_data = {
                    .probe_batch_id = batch_id,
                    .probe_idx = i,
                    .probe_total = MESH_PROBE_BURST_COUNT,
                    .bus_voltage_mv = (uint16_t)(bat.bus_voltage_v * 1000.0f),
                    .current_ma = (int16_t)bat.current_ma,
                    .probe_cmd = (i == 1) ? CMD_TOGGLE_BLUE_LED : 0x00  // Probe #1 carries the remote BLUE LED toggle
                };

                if (packet_build_probe(&probe_pkt, peer.node_id, &probe_data) == ESP_OK) {
                    link_metrics_record_probe_tx(peer.node_id, probe_pkt.seq_num);
                    espnow_driver_send(peer.mac, &probe_pkt);
                }

                // Non-blocking wait between probes (yields CPU to FreeRTOS)
                vTaskDelay(pdMS_TO_TICKS(MESH_PROBE_BURST_INTERVAL_MS));
            }

            ESP_LOGI(TAG, "[PROBE BURST COMPLETE] %d probes dispatched to Node 0x%08lX",
                     MESH_PROBE_BURST_COUNT, (unsigned long)peer.node_id);
        } else {
            // Fallback: broadcast a single command toggle
            mesh_packet_t cmd_pkt;
            const uint8_t broadcast_mac[6] = MESH_BROADCAST_MAC;
            if (packet_build_cmd(&cmd_pkt, MESH_BROADCAST_ID, CMD_TOGGLE_LED, 1) == ESP_OK) {
                espnow_driver_send(broadcast_mac, &cmd_pkt);
                ESP_LOGI(TAG, "[BTN PRESSED] Sent CMD to BROADCAST (no peer online yet) seq=%u", cmd_pkt.seq_num);
            }
        }
    }
}

/**
 * @brief Task 4: Node Table Housekeeping & Link Metrics Summary Task
 * Runs every MESH_STATUS_CHECK_MS (2s) to evaluate node health and print
 * periodic summary tables and battery telemetry.
 */
static void housekeeping_task(void *pvParameters)
{
    ESP_LOGI(TAG, "housekeeping_task started (Priority 2, Check: %d ms)", MESH_STATUS_CHECK_MS);
    uint32_t iteration = 0;

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(MESH_STATUS_CHECK_MS));

        // 1. Evaluate node timeouts (mark nodes >10s inactive as OFFLINE) and invalidate stale link metrics
        node_table_refresh_status();

        // 2. Age the sliding PDR windows of silent peers so PDR_F decays toward 0.0% and ETX refreshes toward INF
        link_metrics_maintenance();

        // 3. Read and log local battery telemetry if sensor is present
        battery_telemetry_t bat;
        ina219_read(&bat);
        if (bat.sensor_present) {
            ESP_LOGI(TAG, "[POWER] Bus: %.2f V | Shunt: %.2f mV | Current: %.1f mA | Power: %.1f mW",
                     bat.bus_voltage_v, bat.shunt_voltage_mv, bat.current_ma, bat.power_mw);
        }

        // 4. Print formatted summaries every ~6 seconds (every 3 iterations)
        if (++iteration % 3 == 0) {
            node_table_print_summary();
            link_metrics_print_report();
        }
    }
}

void app_main(void)
{
    // --- Deep Sleep wake confirmation state machine ---
    // Runs before any driver init. On a GPIO wakeup from Deep Sleep, require D2
    // held for the full MESH_BTN_LONG_HOLD_MS before entering Active mode;
    // accidental taps return to Deep Sleep.
    esp_sleep_wakeup_cause_t wake_cause = esp_sleep_get_wakeup_cause();
    if (wake_cause == ESP_SLEEP_WAKEUP_GPIO) {
        bool hold_ok = button_verify_hold(MESH_BTN_LONG_HOLD_MS);
        if (!hold_ok) {
            // Released early (accidental tap): re-arm wake and return to Deep Sleep
            ESP_LOGW(TAG, "[WAKE] Hold not confirmed - returning to Deep Sleep");
            esp_deep_sleep_enable_gpio_wakeup(BIT(PIN_BTN), ESP_GPIO_WAKEUP_GPIO_LOW);
            esp_deep_sleep_start(); // Never returns
        }

        // Hold confirmed: release GPIO hold on D0 so led_driver_init can reconfigure it
        gpio_hold_dis(PIN_LED_0);
        // Fast-blink Green LED (D0) 6 cycles @ 50ms to confirm Active mode
        led_fast_blink(LED_ID_0, 6, 50);
        // Wait for button release before continuing normal init
        while (gpio_get_level(PIN_BTN) == 0) {
            vTaskDelay(pdMS_TO_TICKS(10));
        }
        vTaskDelay(pdMS_TO_TICKS(MESH_BTN_DEBOUNCE_MS));
        ESP_LOGI(TAG, "[WAKE] Hold confirmed - entering Active mode");
    }

    ESP_LOGI(TAG, "==================================================");
    ESP_LOGI(TAG, " MeshNet V1.0 - Stage 5: Deep Sleep Wake          ");
    ESP_LOGI(TAG, " ESP-IDF v5.5 | PDR/ETX, Probe, Deep Sleep Wake   ");
    ESP_LOGI(TAG, "==================================================");

    // 1. Initialize Layer 1 hardware drivers
    led_driver_init();
    ESP_ERROR_CHECK(antenna_driver_init(ANTENNA_ONBOARD_PCB));
    ESP_ERROR_CHECK(button_driver_init());
    ESP_ERROR_CHECK(ina219_driver_init());

    // 2. Initialize Wi-Fi radio on fixed channel
    ESP_ERROR_CHECK(wifi_radio_init(MESH_WIFI_CHANNEL));

    // 3. Retrieve local MAC and initialize Node Identity Table
    uint8_t my_mac[6] = {0};
    wifi_radio_get_mac(my_mac);
    ESP_ERROR_CHECK(node_table_init(my_mac));

    // 4. Initialize ESP-NOW radio driver
    ESP_ERROR_CHECK(espnow_driver_init());

    // 5. Initialize Link Metrics & ETX tracking
    ESP_ERROR_CHECK(link_metrics_init());

    // 6. Print diagnostic banner
    uint32_t my_id = node_table_get_local_id();
    mesh_antenna_t ant = antenna_get_active();
    bool ina_ok = ina219_is_present();

    ESP_LOGI(TAG, "Local Node ID   : 0x%08lX", (unsigned long)my_id);
    ESP_LOGI(TAG, "Node STA MAC    : %02X:%02X:%02X:%02X:%02X:%02X",
             my_mac[0], my_mac[1], my_mac[2], my_mac[3], my_mac[4], my_mac[5]);
    ESP_LOGI(TAG, "Wi-Fi Channel   : %u", MESH_WIFI_CHANNEL);
    ESP_LOGI(TAG, "Active Antenna  : %s", (ant == ANTENNA_ONBOARD_PCB) ? "ONBOARD CERAMIC" : "EXTERNAL U.FL");
    ESP_LOGI(TAG, "INA219 Sensor   : %s", ina_ok ? "ONLINE (32V/2A)" : "NOT DETECTED (Graceful Fallback)");
    ESP_LOGI(TAG, "==================================================");

    // 7. Spawn non-blocking, event-driven FreeRTOS tasks
    xTaskCreate(radio_rx_task,       "radio_rx",     4096, NULL, 5, NULL);
    xTaskCreate(beacon_task,         "beacon",       3072, NULL, 3, NULL);
    xTaskCreate(button_task,         "button",       3072, NULL, 4, NULL);
    xTaskCreate(housekeeping_task,   "housekeeping", 3072, NULL, 2, NULL);

    ESP_LOGI(TAG, "All Stage 4 tasks spawned successfully. System ready.");
}

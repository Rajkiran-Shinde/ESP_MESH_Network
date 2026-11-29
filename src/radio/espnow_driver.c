#include "espnow_driver.h"
#include "packet_protocol.h"
#include "config.h"

#include <string.h>
#include "esp_now.h"
#include "esp_wifi.h"
#include "esp_log.h"

static const char *TAG = "ESPNOW_DRV";
static QueueHandle_t s_rx_queue = NULL;

/**
 * @brief ESP-NOW receive callback.
 * 
 * STRICT ARCHITECTURE RULE:
 * NEVER block, delay, log (ESP_LOG*), or call esp_now_send() inside this callback.
 * Packets are validated and copied immediately into the FreeRTOS RX queue.
 */
static void espnow_recv_cb(const esp_now_recv_info_t *recv_info, const uint8_t *data, int len)
{
    if (recv_info == NULL || data == NULL || len <= 0 || s_rx_queue == NULL) {
        return;
    }

    const mesh_packet_t *pkt = NULL;
    if (!packet_validate(data, len, &pkt)) {
        return; // Discard non-protocol or corrupted frames
    }

    rx_queue_item_t item;
    memcpy(item.src_mac, recv_info->src_addr, 6);
    item.rssi = (recv_info->rx_ctrl != NULL) ? (int8_t)recv_info->rx_ctrl->rssi : (int8_t)0;

    size_t copy_bytes = packet_wire_len(pkt);
    if (copy_bytes > sizeof(mesh_packet_t)) {
        copy_bytes = sizeof(mesh_packet_t);
    }
    memcpy(&item.packet, pkt, copy_bytes);

    // Non-blocking queue send (timeout = 0) to decouple from Wi-Fi task context
    xQueueSend(s_rx_queue, &item, 0);
}

/**
 * @brief ESP-NOW send callback.
 * 
 * STRICT ARCHITECTURE RULE:
 * Lightweight tracking only. Never block or log here.
 */
static void espnow_send_cb(const esp_now_send_info_t *tx_info, esp_now_send_status_t status)
{
    (void)tx_info;
    (void)status;
}

esp_err_t espnow_driver_init(void)
{
    if (s_rx_queue == NULL) {
        s_rx_queue = xQueueCreate(MESH_RX_QUEUE_LEN, sizeof(rx_queue_item_t));
        if (s_rx_queue == NULL) {
            ESP_LOGE(TAG, "Failed to create ESP-NOW RX queue");
            return ESP_ERR_NO_MEM;
        }
    }

    esp_err_t err = esp_now_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_now_init failed: %s", esp_err_to_name(err));
        return err;
    }

    err = esp_now_register_recv_cb(espnow_recv_cb);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register recv callback: %s", esp_err_to_name(err));
        return err;
    }

    err = esp_now_register_send_cb(espnow_send_cb);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register send callback: %s", esp_err_to_name(err));
        return err;
    }

    // Register broadcast peer (FF:FF:FF:FF:FF:FF)
    uint8_t broadcast_mac[6] = MESH_BROADCAST_MAC;
    err = espnow_driver_ensure_peer(broadcast_mac);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register broadcast peer: %s", esp_err_to_name(err));
        return err;
    }

    ESP_LOGI(TAG, "ESP-NOW driver initialized successfully (Queue size: %d)", MESH_RX_QUEUE_LEN);
    return ESP_OK;
}

esp_err_t espnow_driver_ensure_peer(const uint8_t mac[6])
{
    if (mac == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (esp_now_is_peer_exist(mac)) {
        return ESP_OK;
    }

    esp_now_peer_info_t peer = {0};
    memcpy(peer.peer_addr, mac, ESP_NOW_ETH_ALEN);
    peer.channel = MESH_WIFI_CHANNEL;
    peer.ifidx = WIFI_IF_STA;
    peer.encrypt = false;

    esp_err_t err = esp_now_add_peer(&peer);
    if (err != ESP_OK && err != ESP_ERR_ESPNOW_EXIST) {
        ESP_LOGE(TAG, "esp_now_add_peer failed for %02X:%02X:%02X:%02X:%02X:%02X: %s",
                 mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], esp_err_to_name(err));
        return err;
    }

    return ESP_OK;
}

esp_err_t espnow_driver_send(const uint8_t dst_mac[6], const mesh_packet_t *pkt)
{
    if (dst_mac == NULL || pkt == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = espnow_driver_ensure_peer(dst_mac);
    if (err != ESP_OK) {
        return err;
    }

    size_t len = packet_wire_len(pkt);
    return esp_now_send(dst_mac, (const uint8_t *)pkt, len);
}

bool espnow_driver_receive(rx_queue_item_t *out_item, TickType_t ticks_to_wait)
{
    if (s_rx_queue == NULL || out_item == NULL) {
        return false;
    }
    return (xQueueReceive(s_rx_queue, out_item, ticks_to_wait) == pdTRUE);
}

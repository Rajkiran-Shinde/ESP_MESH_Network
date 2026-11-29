#include "packet_protocol.h"
#include "wifi_radio.h"
#include "config.h"

#include <string.h>
#include "freertos/FreeRTOS.h"

static portMUX_TYPE s_seq_mux = portMUX_INITIALIZER_UNLOCKED;
static uint16_t s_seq_counter = 0;

uint16_t packet_next_seq(void)
{
    portENTER_CRITICAL(&s_seq_mux);
    uint16_t seq = ++s_seq_counter;
    if (seq == 0) {
        seq = ++s_seq_counter; // Avoid sequence number 0
    }
    portEXIT_CRITICAL(&s_seq_mux);
    return seq;
}

size_t packet_wire_len(const mesh_packet_t *pkt)
{
    if (pkt == NULL) {
        return 0;
    }
    return offsetof(mesh_packet_t, payload) + pkt->payload_len;
}

esp_err_t packet_build(mesh_packet_t *pkt, mesh_pkt_type_t type, const uint8_t dst_mac[6],
                       const void *payload, uint8_t payload_len)
{
    if (pkt == NULL || dst_mac == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (payload_len > MESH_MAX_PAYLOAD) {
        return ESP_ERR_INVALID_SIZE;
    }

    pkt->magic = MESH_MAGIC_BYTE;
    pkt->type = (uint8_t)type;
    pkt->seq_num = packet_next_seq();
    
    wifi_radio_get_mac(pkt->src_mac);
    memcpy(pkt->dst_mac, dst_mac, 6);

    pkt->payload_len = payload_len;
    if (payload != NULL && payload_len > 0) {
        memcpy(pkt->payload, payload, payload_len);
    }

    return ESP_OK;
}

esp_err_t packet_build_ack(mesh_packet_t *pkt, const uint8_t dst_mac[6], uint16_t acked_seq)
{
    // The ACK payload carries the 16-bit sequence number being acknowledged
    return packet_build(pkt, PKT_TYPE_ACK, dst_mac, &acked_seq, sizeof(acked_seq));
}

esp_err_t packet_build_cmd(mesh_packet_t *pkt, const uint8_t dst_mac[6], mesh_cmd_type_t cmd, uint8_t target_led)
{
    mesh_cmd_payload_t cmd_payload = {
        .cmd_type = (uint8_t)cmd,
        .target_led = target_led
    };
    return packet_build(pkt, PKT_TYPE_CMD, dst_mac, &cmd_payload, sizeof(cmd_payload));
}

bool packet_validate(const uint8_t *data, int len, const mesh_packet_t **out_pkt)
{
    const size_t header_len = offsetof(mesh_packet_t, payload);
    if (data == NULL || len < (int)header_len) {
        return false;
    }

    const mesh_packet_t *pkt = (const mesh_packet_t *)data;

    if (pkt->magic != MESH_MAGIC_BYTE) {
        return false;
    }

    if (pkt->payload_len > MESH_MAX_PAYLOAD) {
        return false;
    }

    if (len < (int)(header_len + pkt->payload_len)) {
        return false;
    }

    if (out_pkt != NULL) {
        *out_pkt = pkt;
    }

    return true;
}

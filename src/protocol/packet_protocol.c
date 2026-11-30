#include "packet_protocol.h"
#include "node_table.h"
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
        seq = ++s_seq_counter; // Skip 0 on wraparound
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

esp_err_t packet_build(mesh_packet_t *pkt, mesh_pkt_type_t type, uint32_t dst_id,
                       const void *payload, uint8_t payload_len)
{
    if (pkt == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (payload_len > MESH_MAX_PAYLOAD) {
        return ESP_ERR_INVALID_SIZE;
    }

    pkt->magic = MESH_MAGIC_BYTE;
    pkt->type = (uint8_t)type;
    pkt->seq_num = packet_next_seq();
    pkt->src_id = node_table_get_local_id();
    pkt->dst_id = dst_id;

    pkt->payload_len = payload_len;
    if (payload != NULL && payload_len > 0) {
        memcpy(pkt->payload, payload, payload_len);
    }

    return ESP_OK;
}

esp_err_t packet_build_ack(mesh_packet_t *pkt, uint32_t dst_id, uint16_t acked_seq)
{
    // The ACK payload carries the 16-bit sequence number being acknowledged
    return packet_build(pkt, PKT_TYPE_ACK, dst_id, &acked_seq, sizeof(acked_seq));
}

esp_err_t packet_build_cmd(mesh_packet_t *pkt, uint32_t dst_id, mesh_cmd_type_t cmd, uint8_t target_led)
{
    mesh_cmd_payload_t cmd_payload = {
        .cmd_type = (uint8_t)cmd,
        .target_led = target_led
    };
    return packet_build(pkt, PKT_TYPE_CMD, dst_id, &cmd_payload, sizeof(cmd_payload));
}

esp_err_t packet_build_probe(mesh_packet_t *pkt, uint32_t dst_id, const probe_payload_t *probe_data)
{
    return packet_build(pkt, PKT_TYPE_PROBE, dst_id, probe_data, sizeof(probe_payload_t));
}

esp_err_t packet_build_probe_ack(mesh_packet_t *pkt, uint32_t dst_id, const probe_ack_payload_t *ack_data)
{
    return packet_build(pkt, PKT_TYPE_PROBE_ACK, dst_id, ack_data, sizeof(probe_ack_payload_t));
}

bool packet_validate(const uint8_t *data, int len, const mesh_packet_t **out_pkt)
{
    const size_t header_len = offsetof(mesh_packet_t, payload);
    if (data == NULL || len < (int)header_len) {
        return false;
    }

    const mesh_packet_t *pkt = (const mesh_packet_t *)data;

    // 1. Verify magic protocol byte
    if (pkt->magic != MESH_MAGIC_BYTE) {
        return false;
    }

    // 2. Validate payload length bounds
    if (pkt->payload_len > MESH_MAX_PAYLOAD) {
        return false;
    }

    // 3. Ensure full packet arrived
    if (len < (int)(header_len + pkt->payload_len)) {
        return false;
    }

    // 4. Destination filtering: Accept broadcast OR unicast addressed specifically to this node
    uint32_t local_id = node_table_get_local_id();
    if (pkt->dst_id != MESH_BROADCAST_ID && (local_id == MESH_INVALID_ID || pkt->dst_id != local_id)) {
        return false; // Drop unicast packet meant for another node
    }

    if (out_pkt != NULL) {
        *out_pkt = pkt;
    }

    return true;
}

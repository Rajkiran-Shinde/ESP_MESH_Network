#include "link_metrics.h"
#include "config.h"

#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_timer.h"
#include "esp_log.h"

static const char *TAG = "LINK_METRICS";

typedef struct {
    uint16_t seq_num;
    uint32_t peer_id;
    int64_t  tx_time_us;
    bool     active;
} pending_probe_t;

static SemaphoreHandle_t s_metrics_mutex = NULL;
static link_metrics_t s_metrics[MESH_MAX_NODES];
static pending_probe_t s_pending_probes[MESH_PROBE_PENDING_MAX];

static void link_metrics_window_push(link_metrics_t *m, uint8_t received);
static void link_metrics_window_record_seq(link_metrics_t *m, uint16_t seq_num);
static void link_metrics_recompute_pdr(link_metrics_t *m);
static void link_metrics_recalc_etx(link_metrics_t *m);

static link_metrics_t* find_or_alloc_metrics(uint32_t peer_id)
{
    // Search existing
    for (int i = 0; i < MESH_MAX_NODES; i++) {
        if (s_metrics[i].peer_id == peer_id) {
            return &s_metrics[i];
        }
    }
    // Allocate in empty slot
    for (int i = 0; i < MESH_MAX_NODES; i++) {
        if (s_metrics[i].peer_id == MESH_INVALID_ID) {
            s_metrics[i].peer_id = peer_id;
            s_metrics[i].last_rssi = 0;
            s_metrics[i].avg_rssi = 0.0f;
            s_metrics[i].probes_sent = 0;
            s_metrics[i].probe_acks_rx = 0;
            s_metrics[i].forward_pdr = 1.0f;
            s_metrics[i].reverse_pdr = 1.0f;
            s_metrics[i].etx = 1.0f;
            s_metrics[i].last_rtt_us = 0;
            s_metrics[i].avg_rtt_us = 0.0f;
            s_metrics[i].min_rtt_us = 0;
            s_metrics[i].max_rtt_us = 0;
            return &s_metrics[i];
        }
    }
    return NULL;
}

esp_err_t link_metrics_init(void)
{
    if (s_metrics_mutex == NULL) {
        s_metrics_mutex = xSemaphoreCreateMutex();
        if (s_metrics_mutex == NULL) {
            ESP_LOGE(TAG, "Failed to create link metrics mutex");
            return ESP_ERR_NO_MEM;
        }
    }

    xSemaphoreTake(s_metrics_mutex, portMAX_DELAY);
    memset(s_metrics, 0, sizeof(s_metrics));
    for (int i = 0; i < MESH_MAX_NODES; i++) {
        s_metrics[i].peer_id = MESH_INVALID_ID;
        s_metrics[i].etx = 1.0f;
        s_metrics[i].forward_pdr = 1.0f;
        s_metrics[i].reverse_pdr = 1.0f;
    }
    memset(s_pending_probes, 0, sizeof(s_pending_probes));
    xSemaphoreGive(s_metrics_mutex);

    ESP_LOGI(TAG, "Link quality metrics & ETX monitoring initialized");
    return ESP_OK;
}

void link_metrics_record_rx_rssi(uint32_t peer_id, int8_t rssi)
{
    if (peer_id == MESH_INVALID_ID || peer_id == MESH_BROADCAST_ID || s_metrics_mutex == NULL) {
        return;
    }

    xSemaphoreTake(s_metrics_mutex, portMAX_DELAY);
    link_metrics_t *m = find_or_alloc_metrics(peer_id);
    if (m != NULL) {
        m->last_rssi = rssi;
        if (m->avg_rssi == 0.0f) {
            m->avg_rssi = (float)rssi;
        } else {
            m->avg_rssi = (MESH_RSSI_EMA_ALPHA * (float)rssi) + ((1.0f - MESH_RSSI_EMA_ALPHA) * m->avg_rssi);
        }
    }
    xSemaphoreGive(s_metrics_mutex);
}

void link_metrics_record_probe_tx(uint32_t peer_id, uint16_t seq_num)
{
    if (peer_id == MESH_INVALID_ID || s_metrics_mutex == NULL) {
        return;
    }

    xSemaphoreTake(s_metrics_mutex, portMAX_DELAY);
    link_metrics_t *m = find_or_alloc_metrics(peer_id);
    if (m != NULL) {
        m->probes_sent++;
    }

    // Insert into in-flight pending probe ring buffer
    int slot = seq_num % MESH_PROBE_PENDING_MAX;
    s_pending_probes[slot].seq_num = seq_num;
    s_pending_probes[slot].peer_id = peer_id;
    s_pending_probes[slot].tx_time_us = esp_timer_get_time();
    s_pending_probes[slot].active = true;

    xSemaphoreGive(s_metrics_mutex);
}

float link_metrics_on_probe_rx(uint32_t sender_id, uint16_t seq_num, int8_t rssi)
{
    if (sender_id == MESH_INVALID_ID || s_metrics_mutex == NULL) {
        return 1.0f;
    }

    xSemaphoreTake(s_metrics_mutex, portMAX_DELAY);

    // 1. Update smoothed RSSI
    link_metrics_t *m = find_or_alloc_metrics(sender_id);
    if (m != NULL) {
        m->last_rssi = rssi;
        if (m->avg_rssi == 0.0f) {
            m->avg_rssi = (float)rssi;
        } else {
            m->avg_rssi = (MESH_RSSI_EMA_ALPHA * (float)rssi) + ((1.0f - MESH_RSSI_EMA_ALPHA) * m->avg_rssi);
        }
    }

    // 2. Record this probe's sequence in the sliding forward-PDR window:
    //    1 received entry + (gap - 1) missed entries; PDR_F is recomputed from the window.
    link_metrics_window_record_seq(m, seq_num);

    float forward_pdr = m->forward_pdr;

    xSemaphoreGive(s_metrics_mutex);
    return forward_pdr;
}

void link_metrics_on_probe_ack_rx(uint32_t peer_id, const probe_ack_payload_t *ack_data, int8_t local_rx_rssi)
{
    if (peer_id == MESH_INVALID_ID || ack_data == NULL || s_metrics_mutex == NULL) {
        return;
    }

    int64_t now_us = esp_timer_get_time();

    xSemaphoreTake(s_metrics_mutex, portMAX_DELAY);
    link_metrics_t *m = find_or_alloc_metrics(peer_id);
    if (m == NULL) {
        xSemaphoreGive(s_metrics_mutex);
        return;
    }

    // 1. Update RSSI
    m->last_rssi = local_rx_rssi;
    if (m->avg_rssi == 0.0f) {
        m->avg_rssi = (float)local_rx_rssi;
    } else {
        m->avg_rssi = (MESH_RSSI_EMA_ALPHA * (float)local_rx_rssi) + ((1.0f - MESH_RSSI_EMA_ALPHA) * m->avg_rssi);
    }

    // 2. Measure Round-Trip Time (RTT) from in-flight probe buffer
    int slot = ack_data->echoed_seq_num % MESH_PROBE_PENDING_MAX;
    if (s_pending_probes[slot].active &&
        s_pending_probes[slot].seq_num == ack_data->echoed_seq_num &&
        s_pending_probes[slot].peer_id == peer_id) {

        uint32_t rtt_us = (uint32_t)(now_us - s_pending_probes[slot].tx_time_us);
        s_pending_probes[slot].active = false;

        m->last_rtt_us = rtt_us;
        if (m->min_rtt_us == 0 || rtt_us < m->min_rtt_us) {
            m->min_rtt_us = rtt_us;
        }
        if (rtt_us > m->max_rtt_us) {
            m->max_rtt_us = rtt_us;
        }
        if (m->probe_acks_rx == 0) {
            m->avg_rtt_us = (float)rtt_us;
        } else {
            m->avg_rtt_us = (0.2f * (float)rtt_us) + (0.8f * m->avg_rtt_us);
        }

        m->probe_acks_rx++;
    }

    // 3. Update Forward and Reverse PDR
    m->forward_pdr = ack_data->peer_forward_pdr;
    if (m->forward_pdr > 1.0f) m->forward_pdr = 1.0f;
    if (m->forward_pdr < 0.0f) m->forward_pdr = 0.0f;

    if (m->probes_sent > 0) {
        m->reverse_pdr = (float)m->probe_acks_rx / (float)m->probes_sent;
        if (m->reverse_pdr > 1.0f) m->reverse_pdr = 1.0f;
    } else {
        m->reverse_pdr = 1.0f;
    }

    // 4. Calculate Bidirectional Expected Transmission Count (ETX)
    link_metrics_recalc_etx(m);

    xSemaphoreGive(s_metrics_mutex);
}

void link_metrics_reset_peer(uint32_t peer_id)
{
    if (s_metrics_mutex == NULL) return;

    xSemaphoreTake(s_metrics_mutex, portMAX_DELAY);
    link_metrics_t *m = find_or_alloc_metrics(peer_id);
    if (m != NULL) {
        m->probes_sent = 0;
        m->probe_acks_rx = 0;
        m->forward_pdr = 1.0f;
        m->reverse_pdr = 1.0f;
        m->etx = 1.0f;
        m->last_rtt_us = 0;
        m->avg_rtt_us = 0.0f;
        m->min_rtt_us = 0;
        m->max_rtt_us = 0;

        // Clear the sliding forward-PDR window so the next measurement run starts fresh
        memset(m->pdr_window, 0, sizeof(m->pdr_window));
        m->pdr_window_head = 0;
        m->pdr_window_len = 0;
        m->last_rx_seq = 0;
        m->pdr_seq_initialized = false;
        m->pdr_last_eval_ms = 0;
    }
    xSemaphoreGive(s_metrics_mutex);
}

/** Push one entry (1 = received, 0 = missed) into the per-peer sliding window ring buffer. */
static void link_metrics_window_push(link_metrics_t *m, uint8_t received)
{
    m->pdr_window[m->pdr_window_head] = received;
    m->pdr_window_head = (uint8_t)((m->pdr_window_head + 1) % MESH_PDR_WINDOW_SIZE);
    if (m->pdr_window_len < MESH_PDR_WINDOW_SIZE) {
        m->pdr_window_len++;
    }
}

/** Record one inbound sequence number into the sliding window and recompute PDR_F. */
static void link_metrics_window_record_seq(link_metrics_t *m, uint16_t seq_num)
{
    uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000);

    if (!m->pdr_seq_initialized) {
        // First packet from this peer: seed the window with a received entry.
        link_metrics_window_push(m, 1);
        m->pdr_seq_initialized = true;
    } else {
        uint16_t gap = (uint16_t)(seq_num - m->last_rx_seq);
        if (gap == 0) {
            // Duplicate / retransmitted sequence: no new delivery information.
            return;
        }
        // (gap - 1) missed packets, then this received packet
        for (uint16_t g = 1; g < gap; g++) {
            link_metrics_window_push(m, 0);
        }
        link_metrics_window_push(m, 1);
    }

    m->last_rx_seq = seq_num;
    m->pdr_last_eval_ms = now_ms;
    link_metrics_recompute_pdr(m);
}

/** Recompute PDR_F = received entries / total entries in the sliding window. */
static void link_metrics_recompute_pdr(link_metrics_t *m)
{
    if (m->pdr_window_len == 0) {
        m->forward_pdr = 0.0f;
        return;
    }
    uint32_t received = 0;
    for (int i = 0; i < (int)m->pdr_window_len; i++) {
        received += m->pdr_window[i];
    }
    m->forward_pdr = (float)received / (float)m->pdr_window_len;
    if (m->forward_pdr > 1.0f) m->forward_pdr = 1.0f;
    if (m->forward_pdr < 0.0f) m->forward_pdr = 0.0f;
}

/** Recompute ETX = 1.0 / (PDR_F * PDR_R); MESH_ETX_INF when either PDR is 0, capped at MESH_ETX_MAX. */
static void link_metrics_recalc_etx(link_metrics_t *m)
{
    if (m->forward_pdr <= 0.0f || m->reverse_pdr <= 0.0f) {
        m->etx = MESH_ETX_INF;
    } else {
        float etx_calc = 1.0f / (m->forward_pdr * m->reverse_pdr);
        m->etx = (etx_calc > MESH_ETX_MAX) ? MESH_ETX_MAX : etx_calc;
    }
}

void link_metrics_record_rx_seq(uint32_t peer_id, uint16_t seq_num)
{
    if (peer_id == MESH_INVALID_ID || peer_id == MESH_BROADCAST_ID || s_metrics_mutex == NULL) {
        return;
    }

    xSemaphoreTake(s_metrics_mutex, portMAX_DELAY);
    link_metrics_t *m = find_or_alloc_metrics(peer_id);
    if (m != NULL) {
        link_metrics_window_record_seq(m, seq_num);
        link_metrics_recalc_etx(m);
    }
    xSemaphoreGive(s_metrics_mutex);
}

void link_metrics_maintenance(void)
{
    if (s_metrics_mutex == NULL) {
        return;
    }

    uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000);

    xSemaphoreTake(s_metrics_mutex, portMAX_DELAY);
    for (int i = 0; i < MESH_MAX_NODES; i++) {
        link_metrics_t *m = &s_metrics[i];
        if (m->peer_id == MESH_INVALID_ID || !m->pdr_seq_initialized) {
            continue;
        }

        // Only silence longer than the expected beacon interval counts as missed intervals
        uint32_t silence_ms = now_ms - m->pdr_last_eval_ms;
        if (silence_ms <= MESH_HELLO_INTERVAL_MS) {
            continue;
        }

        uint16_t missed_intervals = (uint16_t)(silence_ms / MESH_HELLO_INTERVAL_MS);
        uint8_t pushed = 0;
        while (missed_intervals-- > 0 && pushed < MESH_PDR_WINDOW_SIZE) {
            link_metrics_window_push(m, 0);
            pushed++;
        }

        if (pushed > 0) {
            m->pdr_last_eval_ms += (uint32_t)pushed * MESH_HELLO_INTERVAL_MS;
            link_metrics_recompute_pdr(m);
            link_metrics_recalc_etx(m);
        }
    }
    xSemaphoreGive(s_metrics_mutex);
}

void link_metrics_invalidate_peer(uint32_t peer_id)
{
    if (s_metrics_mutex == NULL) {
        return;
    }

    xSemaphoreTake(s_metrics_mutex, portMAX_DELAY);
    for (int i = 0; i < MESH_MAX_NODES; i++) {
        if (s_metrics[i].peer_id == peer_id) {
            link_metrics_t *m = &s_metrics[i];
            m->forward_pdr = 0.0f;
            m->reverse_pdr = 0.0f;
            m->etx = MESH_ETX_INF;
            m->last_rtt_us = 0;
            m->avg_rtt_us = 0.0f;
            m->min_rtt_us = 0;
            m->max_rtt_us = 0;
            m->probes_sent = 0;
            m->probe_acks_rx = 0;

            memset(m->pdr_window, 0, sizeof(m->pdr_window));
            m->pdr_window_head = 0;
            m->pdr_window_len = 0;
            m->last_rx_seq = 0;
            m->pdr_seq_initialized = false;
            m->pdr_last_eval_ms = 0;
            break;
        }
    }
    xSemaphoreGive(s_metrics_mutex);
}

bool link_metrics_get(uint32_t peer_id, link_metrics_t *out_metrics)
{
    if (out_metrics == NULL || s_metrics_mutex == NULL) return false;

    xSemaphoreTake(s_metrics_mutex, portMAX_DELAY);
    for (int i = 0; i < MESH_MAX_NODES; i++) {
        if (s_metrics[i].peer_id == peer_id) {
            memcpy(out_metrics, &s_metrics[i], sizeof(link_metrics_t));
            xSemaphoreGive(s_metrics_mutex);
            return true;
        }
    }
    xSemaphoreGive(s_metrics_mutex);
    return false;
}

void link_metrics_print_report(void)
{
    if (s_metrics_mutex == NULL) return;

    link_metrics_t snapshot[MESH_MAX_NODES];
    xSemaphoreTake(s_metrics_mutex, portMAX_DELAY);
    memcpy(snapshot, s_metrics, sizeof(snapshot));
    xSemaphoreGive(s_metrics_mutex);

    int active_links = 0;
    for (int i = 0; i < MESH_MAX_NODES; i++) {
        if (snapshot[i].peer_id != MESH_INVALID_ID) {
            active_links++;
        }
    }

    if (active_links == 0) return;

    ESP_LOGI(TAG, "==========================================================================================");
    ESP_LOGI(TAG, "                             LINK QUALITY & ETX METRICS REPORT                            ");
    ESP_LOGI(TAG, "------------------------------------------------------------------------------------------");
    ESP_LOGI(TAG, "  PEER ID   | RSSI(dBm) | EMA RSSI |  PDR_F  |  PDR_R  |  ETX   | RTT AVG(us) | MIN/MAX(us) ");
    ESP_LOGI(TAG, "------------------------------------------------------------------------------------------");

    for (int i = 0; i < MESH_MAX_NODES; i++) {
        if (snapshot[i].peer_id != MESH_INVALID_ID) {
            char etx_str[16];
            char rtt_str[16];
            if (snapshot[i].etx >= MESH_ETX_INF - 0.001f) {
                snprintf(etx_str, sizeof(etx_str), "%s", "INF");
            } else {
                snprintf(etx_str, sizeof(etx_str), "%6.2f", snapshot[i].etx);
            }
            if (snapshot[i].avg_rtt_us > 0.0f) {
                snprintf(rtt_str, sizeof(rtt_str), "%8.1f", snapshot[i].avg_rtt_us);
            } else {
                snprintf(rtt_str, sizeof(rtt_str), "%s", "---");
            }
            ESP_LOGI(TAG, " 0x%08lX |   %4d    |  %6.1f  |  %5.1f%% |  %5.1f%% |  %s  |   %s  | %lu / %lu",
                     (unsigned long)snapshot[i].peer_id,
                     snapshot[i].last_rssi,
                     snapshot[i].avg_rssi,
                     snapshot[i].forward_pdr * 100.0f,
                     snapshot[i].reverse_pdr * 100.0f,
                     etx_str,
                     rtt_str,
                     (unsigned long)snapshot[i].min_rtt_us,
                     (unsigned long)snapshot[i].max_rtt_us);
        }
    }
    ESP_LOGI(TAG, "==========================================================================================");
}

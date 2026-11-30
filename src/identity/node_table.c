#include "node_table.h"
#include "config.h"
#include "link_metrics.h"
#include "espnow_driver.h"

#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_timer.h"
#include "esp_log.h"

static const char *TAG = "NODE_TBL";

static SemaphoreHandle_t s_table_mutex = NULL;
static uint32_t s_local_node_id = MESH_INVALID_ID;
static uint8_t s_local_mac[6] = {0};
static node_entry_t s_nodes[MESH_MAX_NODES];

uint32_t node_generate_id(const uint8_t mac[6])
{
    if (mac == NULL) {
        return MESH_INVALID_ID;
    }

    // 32-bit FNV-1a hash algorithm
    uint32_t hash = 2166136261UL;
    for (int i = 0; i < 6; i++) {
        hash ^= (uint32_t)mac[i];
        hash *= 16777619UL;
    }

    // Ensure hash never collides with sentinel values
    if (hash == MESH_INVALID_ID || hash == MESH_BROADCAST_ID) {
        hash ^= 0x1;
    }

    return hash;
}

esp_err_t node_table_init(const uint8_t local_mac[6])
{
    if (local_mac == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (s_table_mutex == NULL) {
        s_table_mutex = xSemaphoreCreateMutex();
        if (s_table_mutex == NULL) {
            ESP_LOGE(TAG, "Failed to create node table mutex");
            return ESP_ERR_NO_MEM;
        }
    }

    xSemaphoreTake(s_table_mutex, portMAX_DELAY);
    memcpy(s_local_mac, local_mac, 6);
    s_local_node_id = node_generate_id(local_mac);
    memset(s_nodes, 0, sizeof(s_nodes));
    xSemaphoreGive(s_table_mutex);

    ESP_LOGI(TAG, "[IDENTITY] Local MAC=%02X:%02X:%02X:%02X:%02X:%02X -> NODE_ID=0x%08lX",
             local_mac[0], local_mac[1], local_mac[2],
             local_mac[3], local_mac[4], local_mac[5],
             (unsigned long)s_local_node_id);

    return ESP_OK;
}

uint32_t node_table_get_local_id(void)
{
    return s_local_node_id;
}

esp_err_t node_table_upsert(uint32_t node_id, const uint8_t mac[6], int8_t rssi)
{
    if (node_id == MESH_INVALID_ID || node_id == MESH_BROADCAST_ID || mac == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (s_table_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    // Ignore self-reflected transmissions
    if (memcmp(mac, s_local_mac, 6) == 0) {
        return ESP_OK;
    }

    xSemaphoreTake(s_table_mutex, portMAX_DELAY);

    // Duplicate Check 1: Self-collision (Remote node claiming our local ID)
    if (node_id == s_local_node_id && memcmp(mac, s_local_mac, 6) != 0) {
        ESP_LOGE(TAG, "DUPLICATE ID CONFLICT with local node: 0x%08lX claimed by MAC %02X:%02X:%02X:%02X:%02X:%02X",
                 (unsigned long)node_id,
                 mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
        xSemaphoreGive(s_table_mutex);
        return ESP_ERR_INVALID_STATE;
    }

    // Duplicate Check 2: Peer collision (Two different MACs claiming the same Node ID)
    for (int i = 0; i < MESH_MAX_NODES; i++) {
        if (s_nodes[i].status != NODE_STATUS_UNUSED) {
            if (s_nodes[i].node_id == node_id && memcmp(s_nodes[i].mac, mac, 6) != 0) {
                ESP_LOGW(TAG, "DUPLICATE ID DETECTED: 0x%08lX claimed by two MACs (Old: %02X:%02X... New: %02X:%02X...)",
                         (unsigned long)node_id,
                         s_nodes[i].mac[0], s_nodes[i].mac[1],
                         mac[0], mac[1]);
                xSemaphoreGive(s_table_mutex);
                return ESP_ERR_INVALID_STATE;
            }
        }
    }

    int64_t now_ms = esp_timer_get_time() / 1000;

    // Check if node is already registered (by MAC or ID)
    for (int i = 0; i < MESH_MAX_NODES; i++) {
        if (s_nodes[i].status != NODE_STATUS_UNUSED) {
            if (s_nodes[i].node_id == node_id || memcmp(s_nodes[i].mac, mac, 6) == 0) {
                s_nodes[i].node_id = node_id;
                memcpy(s_nodes[i].mac, mac, 6);
                s_nodes[i].last_rssi = rssi;
                s_nodes[i].last_seen_ms = now_ms;
                s_nodes[i].rx_packets++;

                if (s_nodes[i].status == NODE_STATUS_OFFLINE) {
                    s_nodes[i].status = NODE_STATUS_ONLINE;
                    ESP_LOGI(TAG, "[NODE ONLINE] 0x%08lX reconnected (RSSI: %d dBm)",
                             (unsigned long)node_id, rssi);
                }

                xSemaphoreGive(s_table_mutex);
                return ESP_OK;
            }
        }
    }

    // New node: Find free slot or oldest OFFLINE slot to evict
    int target_slot = -1;
    int64_t oldest_offline_ms = INT64_MAX;

    for (int i = 0; i < MESH_MAX_NODES; i++) {
        if (s_nodes[i].status == NODE_STATUS_UNUSED) {
            target_slot = i;
            break;
        } else if (s_nodes[i].status == NODE_STATUS_OFFLINE) {
            if (s_nodes[i].last_seen_ms < oldest_offline_ms) {
                oldest_offline_ms = s_nodes[i].last_seen_ms;
                target_slot = i;
            }
        }
    }

    if (target_slot == -1) {
        ESP_LOGW(TAG, "Node table full (%d online nodes). Cannot register 0x%08lX",
                 MESH_MAX_NODES, (unsigned long)node_id);
        xSemaphoreGive(s_table_mutex);
        return ESP_ERR_NO_MEM;
    }

    // Register new node
    s_nodes[target_slot].node_id = node_id;
    memcpy(s_nodes[target_slot].mac, mac, 6);
    s_nodes[target_slot].last_rssi = rssi;
    s_nodes[target_slot].last_seen_ms = now_ms;
    s_nodes[target_slot].rx_packets = 1;
    s_nodes[target_slot].status = NODE_STATUS_ONLINE;

    xSemaphoreGive(s_table_mutex);

    // Register with ESP-NOW driver for unicast transmission
    espnow_driver_ensure_peer(mac);

    ESP_LOGI(TAG, "[NODE REGISTERED] 0x%08lX (MAC=%02X:%02X:%02X:%02X:%02X:%02X, RSSI: %d dBm, Slot: %d)",
             (unsigned long)node_id,
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5],
             rssi, target_slot);

    return ESP_OK;
}

bool node_table_lookup_mac(uint32_t node_id, uint8_t mac_out[6])
{
    if (node_id == MESH_INVALID_ID || node_id == MESH_BROADCAST_ID || mac_out == NULL || s_table_mutex == NULL) {
        return false;
    }

    xSemaphoreTake(s_table_mutex, portMAX_DELAY);
    for (int i = 0; i < MESH_MAX_NODES; i++) {
        if (s_nodes[i].status != NODE_STATUS_UNUSED && s_nodes[i].node_id == node_id) {
            memcpy(mac_out, s_nodes[i].mac, 6);
            xSemaphoreGive(s_table_mutex);
            return true;
        }
    }
    xSemaphoreGive(s_table_mutex);
    return false;
}

bool node_table_get_first_online(node_entry_t *out_entry)
{
    if (s_table_mutex == NULL) {
        return false;
    }

    xSemaphoreTake(s_table_mutex, portMAX_DELAY);
    for (int i = 0; i < MESH_MAX_NODES; i++) {
        if (s_nodes[i].status == NODE_STATUS_ONLINE) {
            if (out_entry != NULL) {
                memcpy(out_entry, &s_nodes[i], sizeof(node_entry_t));
            }
            xSemaphoreGive(s_table_mutex);
            return true;
        }
    }
    xSemaphoreGive(s_table_mutex);
    return false;
}

void node_table_refresh_status(void)
{
    if (s_table_mutex == NULL) {
        return;
    }

    int64_t now_ms = esp_timer_get_time() / 1000;

    xSemaphoreTake(s_table_mutex, portMAX_DELAY);
    for (int i = 0; i < MESH_MAX_NODES; i++) {
        if (s_nodes[i].status == NODE_STATUS_ONLINE) {
            if ((now_ms - s_nodes[i].last_seen_ms) > MESH_NODE_TIMEOUT_MS) {
                s_nodes[i].status = NODE_STATUS_OFFLINE;
                link_metrics_invalidate_peer(s_nodes[i].node_id);
                ESP_LOGW(TAG, "[NODE OFFLINE] 0x%08lX timed out (Last seen %lld ms ago) - link metrics invalidated",
                         (unsigned long)s_nodes[i].node_id,
                         (long long)(now_ms - s_nodes[i].last_seen_ms));
            }
        }
    }
    xSemaphoreGive(s_table_mutex);
}

void node_table_print_summary(void)
{
    if (s_table_mutex == NULL) {
        return;
    }

    node_entry_t snapshot[MESH_MAX_NODES];
    uint32_t local_id = 0;
    uint8_t local_mac[6] = {0};
    int64_t now_ms = esp_timer_get_time() / 1000;

    // Snapshot under mutex
    xSemaphoreTake(s_table_mutex, portMAX_DELAY);
    local_id = s_local_node_id;
    memcpy(local_mac, s_local_mac, 6);
    memcpy(snapshot, s_nodes, sizeof(snapshot));
    xSemaphoreGive(s_table_mutex);

    // Print summary without holding the mutex
    ESP_LOGI(TAG, "==========================================================================================");
    ESP_LOGI(TAG, "                                MESHNET NODE TABLE SUMMARY                                ");
    ESP_LOGI(TAG, " Local Node: 0x%08lX | MAC: %02X:%02X:%02X:%02X:%02X:%02X | Table Limit: %d nodes",
             (unsigned long)local_id,
             local_mac[0], local_mac[1], local_mac[2],
             local_mac[3], local_mac[4], local_mac[5],
             MESH_MAX_NODES);
    ESP_LOGI(TAG, "------------------------------------------------------------------------------------------");
    ESP_LOGI(TAG, " SLOT |  NODE ID   |        MAC        |  STATUS | RSSI (dBm) | AGE (ms) | RX PACKETS |  PDR_F | PDR_R |   ETX   | RTT AVG(us)");
    ESP_LOGI(TAG, "--------------------------------------------------------------------------------------------------------------------------");

    int active_count = 0;
    int online_count = 0;

    for (int i = 0; i < MESH_MAX_NODES; i++) {
        if (snapshot[i].status != NODE_STATUS_UNUSED) {
            active_count++;
            if (snapshot[i].status == NODE_STATUS_ONLINE) {
                online_count++;
            }
            int64_t age = now_ms - snapshot[i].last_seen_ms;
            const char *status_str = (snapshot[i].status == NODE_STATUS_ONLINE) ? "ONLINE " : "OFFLINE";
            bool is_offline = (snapshot[i].status == NODE_STATUS_OFFLINE);

            // Snapshot link metrics for this peer (OFFLINE peers report invalidated zeros)
            link_metrics_t m;
            bool have_metrics = link_metrics_get(snapshot[i].node_id, &m);

            float pdr_f = 0.0f;
            float pdr_r = 0.0f;
            char etx_buf[16];
            char rtt_buf[16];
            const char *etx_str = "   ---";
            const char *rtt_str = "   ---";

            if (is_offline) {
                snprintf(etx_buf, sizeof(etx_buf), "%s", "INF");
                snprintf(rtt_buf, sizeof(rtt_buf), "%s", "---");
                etx_str = etx_buf;
                rtt_str = rtt_buf;
            } else if (have_metrics) {
                pdr_f = m.forward_pdr;
                pdr_r = m.reverse_pdr;
                if (m.etx >= MESH_ETX_INF - 0.001f) {
                    snprintf(etx_buf, sizeof(etx_buf), "%s", "INF");
                } else {
                    snprintf(etx_buf, sizeof(etx_buf), "%6.2f", m.etx);
                }
                if (m.avg_rtt_us > 0.0f) {
                    snprintf(rtt_buf, sizeof(rtt_buf), "%8.1f", m.avg_rtt_us);
                } else {
                    snprintf(rtt_buf, sizeof(rtt_buf), "%s", "---");
                }
                etx_str = etx_buf;
                rtt_str = rtt_buf;
            }

            ESP_LOGI(TAG, "  %02d  | 0x%08lX | %02X:%02X:%02X:%02X:%02X:%02X | %s |    %4d    |  %7lld |   %8lu | %5.1f%% | %5.1f%% |  %s  |   %s   ",
                     i,
                     (unsigned long)snapshot[i].node_id,
                     snapshot[i].mac[0], snapshot[i].mac[1], snapshot[i].mac[2],
                     snapshot[i].mac[3], snapshot[i].mac[4], snapshot[i].mac[5],
                     status_str,
                     snapshot[i].last_rssi,
                     (long long)age,
                     (unsigned long)snapshot[i].rx_packets,
                     pdr_f * 100.0f,
                     pdr_r * 100.0f,
                     etx_str,
                     rtt_str);
        }
    }

    if (active_count == 0) {
        ESP_LOGI(TAG, "      (No neighbor nodes discovered yet - broadcasting beacons...)");
    }

    ESP_LOGI(TAG, "------------------------------------------------------------------------------------------");
    ESP_LOGI(TAG, " Summary: %d Active Node(s) (%d Online, %d Offline)",
             active_count, online_count, active_count - online_count);
    ESP_LOGI(TAG, "==========================================================================================");
}

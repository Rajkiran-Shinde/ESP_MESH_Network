#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "nvs_flash.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_mac.h"
#include "esp_log.h"

#include "pin_config.h"
#include "led_driver.h"
#include "antenna_driver.h"

#define TARGET_WIFI_CHANNEL 6

static const char *TAG = "STAGE1";

static void init_button(void)
{
    gpio_config_t btn_cfg = {
        .pin_bit_mask = (1ULL << PIN_BTN),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&btn_cfg);
}

void app_main(void)
{
    // 1. Initialize NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    // 2. Initialize Layer 1 Hardware Drivers
    led_driver_init();
    init_button();
    ESP_ERROR_CHECK(antenna_driver_init(ANTENNA_ONBOARD_PCB));

    // 3. Initialize Wi-Fi STA & Lock Channel
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    wifi_init_config_t wifi_cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wifi_cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_channel(TARGET_WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE));

    // 4. Print Hardware Validation Report
    uint8_t mac[6] = {0};
    uint8_t active_ch = 0;
    wifi_second_chan_t second_ch;

    ESP_ERROR_CHECK(esp_read_mac(mac, ESP_MAC_WIFI_STA));
    ESP_ERROR_CHECK(esp_wifi_get_channel(&active_ch, &second_ch));

    mesh_antenna_t active_ant = antenna_get_active();

    ESP_LOGI(TAG, "=========================================");
    ESP_LOGI(TAG, "Active Antenna : %s", 
             (active_ant == ANTENNA_ONBOARD_PCB) ? "ONBOARD PCB" : "EXTERNAL U.FL");
    ESP_LOGI(TAG, "STA MAC Address: %02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    ESP_LOGI(TAG, "Wi-Fi Channel  : %u", active_ch);
    ESP_LOGI(TAG, "=========================================");

    // 5. Hardware Test Loop
    bool phase = false;
    while (1) {
        if (gpio_get_level(PIN_BTN) == 0) {
            led_set(LED_ID_0, true);
            led_set(LED_ID_1, true);
            ESP_LOGI(TAG, "Button D2 PRESSED -> D0 & D1 ON");
        } else {
            led_set(LED_ID_0, phase);
            led_set(LED_ID_1, !phase);
            phase = !phase;
        }
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}
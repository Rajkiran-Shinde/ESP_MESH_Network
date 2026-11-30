#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_sleep.h"
#include "esp_log.h"

#include "sleep_driver.h"
#include "led_driver.h"
#include "pin_config.h"
#include "config.h"

static const char *TAG = "SLEEP_DRIVER";

static void arm_gpio_wakeup_and_sleep(void)
{
    // Turn off both LEDs and lock D0 LOW during Deep Sleep
    led_set(LED_ID_0, false);
    led_set(LED_ID_1, false);
    gpio_hold_en(PIN_LED_0);

    // Keep internal pull-up active on D2 (GPIO2) across Deep Sleep so it never floats LOW
    gpio_set_direction(PIN_BTN, GPIO_MODE_INPUT);
    gpio_pullup_en(PIN_BTN);
    gpio_pulldown_dis(PIN_BTN);
    gpio_sleep_set_pull_mode(PIN_BTN, GPIO_PULLUP_ONLY);
    gpio_hold_en(PIN_BTN);

    // Arm active-LOW GPIO wakeup on D2
    esp_deep_sleep_enable_gpio_wakeup(1ULL << PIN_BTN, ESP_GPIO_WAKEUP_GPIO_LOW);

    ESP_LOGI(TAG, "Entering Deep Sleep now (Wake on GPIO %d LOW).", PIN_BTN);
    esp_deep_sleep_start(); // Never returns
}

void sleep_driver_handle_wake(uint32_t confirm_hold_ms)
{
    // 1. Release Deep Sleep holds and initialize LED + Button pads first
    gpio_hold_dis(PIN_LED_0);
    gpio_hold_dis(PIN_BTN);
    led_driver_init();

    gpio_config_t btn_cfg = {
        .pin_bit_mask = (1ULL << PIN_BTN),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&btn_cfg);

    // 2. If cold boot / reset (not GPIO wake), proceed directly to normal startup
    if (esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_GPIO) {
        return;
    }

    // 3. Phone-style wake confirmation: pulse D0 while holding for confirm_hold_ms
    uint32_t held_ms = 0;
    bool confirmed = false;

    while (gpio_get_level(PIN_BTN) == 0) {
        if ((held_ms % MESH_BTN_WAKE_BLINK_MS) < MESH_BTN_POLL_INTERVAL_MS) {
            led_toggle(LED_ID_0);
        }
        if (held_ms >= confirm_hold_ms) {
            confirmed = true;
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(MESH_BTN_POLL_INTERVAL_MS));
        held_ms += MESH_BTN_POLL_INTERVAL_MS;
    }

    if (!confirmed) {
        ESP_LOGW(TAG, "[WAKE] Hold not confirmed - returning to Deep Sleep.");
        arm_gpio_wakeup_and_sleep();
    }

    // 4. Wake confirmed: solid ON until user releases button, then boot mesh
    led_set(LED_ID_0, true);
    uint32_t release_wait = 0;
    while (gpio_get_level(PIN_BTN) == 0 && release_wait < MESH_BTN_RELEASE_TIMEOUT_MS) {
        vTaskDelay(pdMS_TO_TICKS(10));
        release_wait += 10;
    }
    led_set(LED_ID_0, false);
    vTaskDelay(pdMS_TO_TICKS(MESH_BTN_DEBOUNCE_MS));
    ESP_LOGI(TAG, "[WAKE] Hold confirmed - entering Active mode.");
}

void sleep_driver_enter(void)
{
    // Wait for user to release button before arming LOW-level wakeup
    uint32_t release_wait = 0;
    while (gpio_get_level(PIN_BTN) == 0 && release_wait < MESH_BTN_RELEASE_TIMEOUT_MS) {
        vTaskDelay(pdMS_TO_TICKS(10));
        release_wait += 10;
    }
    vTaskDelay(pdMS_TO_TICKS(MESH_BTN_DEBOUNCE_MS));

    arm_gpio_wakeup_and_sleep();
    while (1) {
        vTaskDelay(portMAX_DELAY);
    }
}
#include "button_driver.h"
#include "led_driver.h"
#include "pin_config.h"
#include "config.h"

#include "driver/gpio.h"
#include "esp_timer.h"
#include "esp_log.h"

static const char *TAG = "BTN_DRIVER";
static QueueHandle_t s_btn_queue = NULL;
static int64_t s_last_press_time = 0;

/**
 * @brief IRAM-resident ISR handler for button falling edge.
 * NEVER blocks, logs, or delays. Passes an event notification into the FreeRTOS queue.
 */
static void IRAM_ATTR button_isr_handler(void *arg)
{
    (void)arg;
    BaseType_t higher_prio_woken = pdFALSE;
    uint32_t evt = 1;

    if (s_btn_queue != NULL) {
        xQueueSendFromISR(s_btn_queue, &evt, &higher_prio_woken);
        if (higher_prio_woken == pdTRUE) {
            portYIELD_FROM_ISR();
        }
    }
}

esp_err_t button_driver_init(void)
{
    if (s_btn_queue == NULL) {
        s_btn_queue = xQueueCreate(8, sizeof(uint32_t));
        if (s_btn_queue == NULL) {
            ESP_LOGE(TAG, "Failed to create button ISR queue");
            return ESP_ERR_NO_MEM;
        }
    }

    gpio_config_t btn_cfg = {
        .pin_bit_mask = (1ULL << PIN_BTN),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_NEGEDGE
    };

    esp_err_t err = gpio_config(&btn_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "gpio_config failed: %s", esp_err_to_name(err));
        return err;
    }

    // Install ISR service (ESP_ERR_INVALID_STATE means already installed by another driver)
    err = gpio_install_isr_service(0);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "gpio_install_isr_service failed: %s", esp_err_to_name(err));
        return err;
    }

    err = gpio_isr_handler_add(PIN_BTN, button_isr_handler, NULL);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "gpio_isr_handler_add failed: %s", esp_err_to_name(err));
        return err;
    }

    ESP_LOGI(TAG, "Button initialized on GPIO %d (Active-LOW, ISR Negedge)", PIN_BTN);
    return ESP_OK;
}

bool button_wait_for_press(TickType_t ticks_to_wait)
{
    if (s_btn_queue == NULL) {
        return false;
    }

    TickType_t start_tick = xTaskGetTickCount();

    while (1) {
        TickType_t wait_remaining = portMAX_DELAY;
        if (ticks_to_wait != portMAX_DELAY) {
            TickType_t elapsed = xTaskGetTickCount() - start_tick;
            if (elapsed >= ticks_to_wait) {
                return false;
            }
            wait_remaining = ticks_to_wait - elapsed;
        }

        uint32_t evt = 0;
        if (xQueueReceive(s_btn_queue, &evt, wait_remaining) != pdTRUE) {
            return false; // Timed out
        }

        int64_t now = esp_timer_get_time();
        if ((now - s_last_press_time) < (int64_t)(MESH_BTN_DEBOUNCE_MS * 1000)) {
            // Ignore rapid bouncing interrupts during refractory period
            continue;
        }

        // Non-blocking wait for mechanical contact stabilization
        vTaskDelay(pdMS_TO_TICKS(MESH_BTN_DEBOUNCE_MS));

        // Confirm button is still held down (active-LOW)
        if (gpio_get_level(PIN_BTN) == 0) {
            s_last_press_time = esp_timer_get_time();
            xQueueReset(s_btn_queue); // Flush all bounce events queued during the stabilization delay
            return true;
        }
    }
}

bool button_wait_for_event(TickType_t ticks_to_wait, button_event_t *out_event)
{
    if (!button_wait_for_press(ticks_to_wait)) {
        return false;
    }

    uint32_t held_ms = MESH_BTN_DEBOUNCE_MS;

    while (gpio_get_level(PIN_BTN) == 0) {
        // Phone-style feedback: blink Green LED (D0) while charging hold
        if ((held_ms % MESH_BTN_HOLD_BLINK_MS) < MESH_BTN_POLL_INTERVAL_MS) {
            led_toggle(LED_ID_0);
        }

        // Fire immediately once threshold is reached (do not wait for release)
        if (held_ms >= MESH_BTN_LONG_HOLD_MS) {
            led_set(LED_ID_0, true); // Solid ON = "Release now, entering sleep"
            *out_event = BUTTON_EVENT_LONG_HOLD;
            return true;
        }

        vTaskDelay(pdMS_TO_TICKS(MESH_BTN_POLL_INTERVAL_MS));
        held_ms += MESH_BTN_POLL_INTERVAL_MS;
    }

    // Released early -> flush any release bounce and return clean short press
    led_set(LED_ID_0, false);
    vTaskDelay(pdMS_TO_TICKS(MESH_BTN_DEBOUNCE_MS));
    if (s_btn_queue != NULL) {
        xQueueReset(s_btn_queue);
    }
    *out_event = BUTTON_EVENT_SHORT_PRESS;
    return true;
}

bool button_verify_hold(uint32_t hold_ms)
{
    int64_t start_us = esp_timer_get_time();
    int64_t target_us = (int64_t)hold_ms * 1000LL;

    while (1) {
        int64_t now_us = esp_timer_get_time();
        if ((now_us - start_us) >= target_us) {
            return true; // Held for the full duration
        }
        if (gpio_get_level(PIN_BTN) != 0) {
            return false; // Released early (accidental tap)
        }
        vTaskDelay(pdMS_TO_TICKS(MESH_BTN_POLL_INTERVAL_MS));
    }
}
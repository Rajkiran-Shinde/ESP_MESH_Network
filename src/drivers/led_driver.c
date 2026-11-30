#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "led_driver.h"
#include "pin_config.h"
#include "config.h"

static bool s_led_state[2] = {false, false};
static bool s_low_bat_alert = false;
static bool s_alert_blink_phase = false;
static esp_timer_handle_t s_alert_timer = NULL;

static gpio_num_t get_gpio(led_id_t id)
{
    return (id == LED_ID_0) ? PIN_LED_0 : PIN_LED_1;
}

static void apply_gpio(led_id_t id, bool on)
{
    s_led_state[id] = on;
    gpio_set_level(get_gpio(id), on ? 1 : 0);  // Active-HIGH
}

static void low_bat_timer_cb(void *arg)
{
    (void)arg;
    if (!s_low_bat_alert) {
        return;
    }
    s_alert_blink_phase = !s_alert_blink_phase;
    apply_gpio(LED_ID_0, s_alert_blink_phase);
    apply_gpio(LED_ID_1, s_alert_blink_phase);
}

void led_driver_init(void)
{
    gpio_config_t cfg = {
        .pin_bit_mask = (1ULL << PIN_LED_0) | (1ULL << PIN_LED_1),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&cfg);

    if (s_alert_timer == NULL) {
        const esp_timer_create_args_t timer_args = {
            .callback = &low_bat_timer_cb,
            .name = "led_low_bat"
        };
        esp_timer_create(&timer_args, &s_alert_timer);
    }

    s_low_bat_alert = false;
    s_alert_blink_phase = false;
    apply_gpio(LED_ID_0, false);
    apply_gpio(LED_ID_1, false);
}

void led_set(led_id_t id, bool on)
{
    if (id != LED_ID_0 && id != LED_ID_1) {
        return;
    }
    if (s_low_bat_alert) {
        return; // Keep dual-LED low-battery alert visible without interruption
    }
    apply_gpio(id, on);
}

void led_toggle(led_id_t id)
{
    if (id != LED_ID_0 && id != LED_ID_1) {
        return;
    }
    led_set(id, !s_led_state[id]);
}

void led_fast_blink(led_id_t id, int cycles, int interval_ms)
{
    for (int i = 0; i < cycles; i++) {
        led_set(id, true);
        vTaskDelay(pdMS_TO_TICKS(interval_ms));
        led_set(id, false);
        vTaskDelay(pdMS_TO_TICKS(interval_ms));
    }
}

void led_set_low_battery_alert(bool active)
{
    if (active == s_low_bat_alert) {
        return;
    }

    s_low_bat_alert = active;

    if (active) {
        s_alert_blink_phase = true;
        apply_gpio(LED_ID_0, true);
        apply_gpio(LED_ID_1, true);
        if (s_alert_timer != NULL) {
            esp_timer_start_periodic(s_alert_timer, (uint64_t)MESH_BAT_LOW_BLINK_MS * 1000ULL);
        }
    } else {
        if (s_alert_timer != NULL) {
            esp_timer_stop(s_alert_timer);
        }
        s_alert_blink_phase = false;
        apply_gpio(LED_ID_0, false);
        apply_gpio(LED_ID_1, false);
    }
}
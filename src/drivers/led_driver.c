#include "freertos/task.h"
#include "led_driver.h"
#include "pin_config.h"

static bool s_led_state[2] = {false, false};

static gpio_num_t get_gpio(led_id_t id)
{
    return (id == LED_ID_0) ? PIN_LED_0 : PIN_LED_1;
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

    led_set(LED_ID_0, false);
    led_set(LED_ID_1, false);
}

void led_set(led_id_t id, bool on)
{
    s_led_state[id] = on;
    gpio_set_level(get_gpio(id), on ? 1 : 0);  // Active-HIGH
}

void led_toggle(led_id_t id)
{
    led_set(id, !s_led_state[id]);
}

void led_fast_blink(led_id_t id, int cycles, int interval_ms)
{
    for (int i = 0; i < cycles; i++) {
        led_set(id, true);   // Turn LED ON
        vTaskDelay(pdMS_TO_TICKS(interval_ms));
        led_set(id, false);  // Turn LED OFF
        vTaskDelay(pdMS_TO_TICKS(interval_ms));
    }
}
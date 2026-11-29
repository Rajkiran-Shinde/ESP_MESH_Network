#ifndef LED_DRIVER_H
#define LED_DRIVER_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    LED_ID_0 = 0,  // D0 (GPIO0)
    LED_ID_1 = 1   // D1 (GPIO1)
} led_id_t;

void led_driver_init(void);
void led_set(led_id_t id, bool on);
void led_toggle(led_id_t id);

#endif
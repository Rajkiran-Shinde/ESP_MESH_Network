#ifndef PIN_CONFIG_H
#define PIN_CONFIG_H

#include "driver/gpio.h"

// External LEDs (Active-HIGH)
#define PIN_LED_0           GPIO_NUM_0   // D0
#define PIN_LED_1           GPIO_NUM_1   // D1

// User Push Button (Active-LOW with internal pull-up)
#define PIN_BTN             GPIO_NUM_2   // D2

// INA219 I2C Bus (Stage 4)
#define PIN_I2C_SDA         GPIO_NUM_22  // D4
#define PIN_I2C_SCL         GPIO_NUM_23  // D5

// Onboard Ceramic Antenna RF Switch
#define PIN_RF_SWITCH_EN    GPIO_NUM_3   // LOW = RF switch enabled
#define PIN_RF_ANT_SELECT   GPIO_NUM_14  // LOW = Onboard ceramic antenna

#endif
#ifndef DRIVER_LED_H
#define DRIVER_LED_H

#include "gd32f4xx.h"

#define LED1_GPIO_PORT    GPIOD
#define LED1_GPIO_PIN     GPIO_PIN_10
#define LED1_GPIO_CLOCK   RCU_GPIOD

void led1_init(void);
void led1_toggle(void);

#endif

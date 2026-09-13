#ifndef DRIVER_LED_H
#define DRIVER_LED_H

#include "gd32f4xx.h"

/* M11：PD10为系统运行灯，PD11为自动采集状态灯。 */
#define LED1_GPIO_PORT    GPIOD
#define LED1_GPIO_PIN     GPIO_PIN_10
#define LED1_GPIO_CLOCK   RCU_GPIOD
#define LED2_GPIO_PORT    GPIOD
#define LED2_GPIO_PIN     GPIO_PIN_11
#define LED2_GPIO_CLOCK   RCU_GPIOD

void led1_init(void);
void led1_toggle(void);
void led2_set(uint8_t on);

#endif /* DRIVER_LED_H */

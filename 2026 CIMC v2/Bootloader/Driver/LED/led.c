#include "led.h"

void led1_init(void)
{
    rcu_periph_clock_enable(LED1_GPIO_CLOCK);
    gpio_mode_set(LED1_GPIO_PORT, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, LED1_GPIO_PIN);
    gpio_output_options_set(LED1_GPIO_PORT, GPIO_OTYPE_PP, GPIO_OSPEED_50MHZ, LED1_GPIO_PIN);
    gpio_bit_reset(LED1_GPIO_PORT, LED1_GPIO_PIN);
}

void led1_toggle(void)
{
    gpio_bit_toggle(LED1_GPIO_PORT, LED1_GPIO_PIN);
}

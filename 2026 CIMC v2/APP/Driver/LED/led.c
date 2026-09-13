#include "led.h"

void led1_init(void)
{
    rcu_periph_clock_enable(LED1_GPIO_CLOCK);

    gpio_mode_set(LED1_GPIO_PORT,
                  GPIO_MODE_OUTPUT,
                  GPIO_PUPD_NONE,
                  LED1_GPIO_PIN | LED2_GPIO_PIN);
    gpio_output_options_set(LED1_GPIO_PORT,
                            GPIO_OTYPE_PP,
                            GPIO_OSPEED_50MHZ,
                            LED1_GPIO_PIN | LED2_GPIO_PIN);
    /* 上电时系统灯和采集灯均从熄灭状态开始。 */
    gpio_bit_reset(LED1_GPIO_PORT, LED1_GPIO_PIN | LED2_GPIO_PIN);
}

void led1_toggle(void)
{
    gpio_bit_toggle(LED1_GPIO_PORT, LED1_GPIO_PIN);
}

void led2_set(uint8_t on)
{
    /* 自动上报期间常亮，停止后立即熄灭。 */
    gpio_bit_write(LED2_GPIO_PORT,
                   LED2_GPIO_PIN,
                   (on != 0U) ? SET : RESET);
}

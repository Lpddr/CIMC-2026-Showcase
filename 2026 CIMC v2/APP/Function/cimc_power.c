/*
 * 文件作用：实现M13深度睡眠、RTC唤醒以及系统时钟/外设恢复。
 * 执行顺序必须保持为：准备唤醒源 -> 关闭外设 -> WFI -> 恢复时钟 -> 恢复外设。
 */
#include "cimc_power.h"

#include "bl_partition.h"
#include "cimc_app.h"
#include "cimc_sample.h"
#include "cimc_time.h"
#include "gd30ad3344.h"
#include "led.h"
#include "oled.h"
#include "systick.h"
#include "usart.h"

#include "gd32f4xx.h"

#define CIMC_DEEP_SLEEP_SECONDS          10U

/* ADC0扫描DMA固定使用DMA1 CH4，与adc.c中的硬件配置保持一致。 */
#define CIMC_ADC_DMA                     DMA1
#define CIMC_ADC_DMA_CHANNEL             DMA_CH4

static void gpio_enter_low_leakage_state(void)
{
    /* 先关闭外部器件并固定控制脚，防止RS485误进入发送或SPI片选悬空。 */
    OLED_DisPlay_Off();
    gpio_bit_reset(LED1_GPIO_PORT, LED1_GPIO_PIN | LED2_GPIO_PIN);
    RS485_RX_ENABLE();
    GD30_CS_HIGH();

    /* 已停用的信号脚改为无上下拉模拟输入，减少数字输入悬空电流。 */
    gpio_mode_set(GPIOA, GPIO_MODE_ANALOG, GPIO_PUPD_NONE,
                  GPIO_PIN_4 | GPIO_PIN_9 | GPIO_PIN_10);
    gpio_mode_set(GPIOB, GPIO_MODE_ANALOG, GPIO_PUPD_NONE,
                  GPIO_PIN_8 | GPIO_PIN_9);
    gpio_mode_set(GPIOC, GPIO_MODE_ANALOG, GPIO_PUPD_NONE,
                  GPIO_PIN_0 | GPIO_PIN_1);
    gpio_mode_set(GPIOD, GPIO_MODE_ANALOG, GPIO_PUPD_NONE,
                  GPIO_PIN_5 | GPIO_PIN_6 | GPIO_PIN_10 | GPIO_PIN_11);
    gpio_mode_set(GPIOE, GPIO_MODE_ANALOG, GPIO_PUPD_NONE,
                  GPIO_PIN_12 | GPIO_PIN_13 | GPIO_PIN_14);
}

static void peripherals_suspend(void)
{
    /* SysTick不能在睡眠期间每1ms唤醒CPU。 */
    SysTick->CTRL &= ~SysTick_CTRL_TICKINT_Msk;

    /* 停止USART1接收DMA，并关闭调试串口和RS485串口。 */
    usart_dma_receive_config(RS485_USART, USART_RECEIVE_DMA_DISABLE);
    dma_channel_disable(RS485_RX_DMA, RS485_RX_DMA_CHANNEL);
    usart_disable(RS485_USART);
    usart_disable(DEBUG_USART);

    /* 停止片内ADC循环采样和DAC输出。 */
    adc_dma_mode_disable(ADC0);
    adc_disable(ADC0);
    dma_channel_disable(CIMC_ADC_DMA, CIMC_ADC_DMA_CHANNEL);
    dac_disable(DAC0, DAC_OUT0);

    /* 停止PT100片外ADC使用的SPI3及两路DMA。 */
    spi_dma_disable(GD30_SPI, SPI_DMA_RECEIVE);
    spi_dma_disable(GD30_SPI, SPI_DMA_TRANSMIT);
    dma_channel_disable(GD30_DMA, GD30_DMA_CHANNEL_RX);
    dma_channel_disable(GD30_DMA, GD30_DMA_CHANNEL_TX);
    spi_disable(GD30_SPI);

    gpio_enter_low_leakage_state();

    /* 外设状态已安全固定，再关闭非必要外设时钟以降低功耗。 */
    rcu_periph_clock_disable(RCU_USART0);
    rcu_periph_clock_disable(RCU_USART1);
    rcu_periph_clock_disable(RCU_ADC0);
    rcu_periph_clock_disable(RCU_DAC);
    rcu_periph_clock_disable(GD30_SPI_RCU);
    rcu_periph_clock_disable(RCU_DMA0);
    rcu_periph_clock_disable(RCU_DMA1);
}

static void system_clock_resume(void)
{
    /* 深睡唤醒时CPU先使用内部时钟，必须重建PLL和总线分频。 */
    SystemInit();
    SystemCoreClockUpdate();

    /* APP由Bootloader偏移启动，恢复后再次明确向量表仍指向APP1。 */
    SCB->VTOR = BL_APP1_START_ADDR;
    __DSB();
    __ISB();
}

static void peripherals_resume(void)
{
    /* 先恢复1ms时间基准，后续OLED和ADC初始化中的延时才能工作。 */
    systick_config();
    led1_init();
    OLED_Init();
    bsp_usart0_init();

    /* USART1先按默认值初始化，再应用Flash中保存的实际波特率。 */
    bsp_usart1_init();
    bsp_usart1_set_baudrate(
        cimc_baud_code_to_value(cimc_get_baud_code()));

    /* 重新建立ADC、DAC和PT100；DAC会恢复Flash中保存的输出值。 */
    (void)cimc_sample_init();
}

bool cimc_power_enter_deep_sleep(void)
{
    rcu_periph_clock_enable(RCU_PMU);

    /* 唤醒源配置失败时绝不能进入一个没有退出条件的深睡眠。 */
    if (!cimc_time_prepare_wakeup(CIMC_DEEP_SLEEP_SECONDS)) {
        return false;
    }

    debug_usart_write("[M13] enter deep sleep for 10s\r\n");
	
    peripherals_suspend();
    pmu_flag_clear(PMU_FLAG_RESET_WAKEUP);
    pmu_flag_clear(PMU_FLAG_RESET_STANDBY);

    /* WFI让CPU等待中断；若被杂散中断提前唤醒，则继续睡到RTC事件到达。 */
    do {//  CPU暂停执行→ 等待一个已经允许的中断, 此时RTC仍然在低速时钟下计时。

        pmu_to_deepsleepmode(PMU_LDO_LOWPOWER,
                             PMU_LOWDRIVER_DISABLE,
                             WFI_CMD);
    } while (!cimc_time_wakeup_happened());

    cimc_time_stop_wakeup();
    system_clock_resume();
    peripherals_resume();
    debug_usart_write("[M13] RTC wakeup and peripherals restored\r\n");
    return true;
}

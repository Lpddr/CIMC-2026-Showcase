/*
 * 文件作用：配置ADC0扫描PC0和PC1，并由DMA循环保存两路12位采样值。
 * CPU读取缓存即可获得最新结果，不需要为每个采样点进入一次中断。
 */
#include "adc.h"

#include "gd32f4xx.h"
#include "systick.h"

#define BSP_ADC_DMA                 DMA1
#define BSP_ADC_DMA_CHANNEL         DMA_CH4
#define BSP_ADC_DMA_SUBPERIPHERAL   DMA_SUBPERI0

/* DMA按ADC扫描顺序循环写入：下标0对应CH0，下标1对应CH1。 */
static volatile uint16_t s_adc_raw[BSP_ADC_INPUT_COUNT];
static bool s_adc_ready;

static void adc_gpio_init(void)
{
    rcu_periph_clock_enable(RCU_GPIOC);

    /* 模拟输入关闭数字上下拉，避免影响被测电压。 */
    gpio_mode_set(GPIOC,
                  GPIO_MODE_ANALOG,
                  GPIO_PUPD_NONE,
                  GPIO_PIN_0 | GPIO_PIN_1);
}

static void adc_dma_init(void)
{
    dma_single_data_parameter_struct dma_config;

    rcu_periph_clock_enable(RCU_DMA1);
    dma_deinit(BSP_ADC_DMA, BSP_ADC_DMA_CHANNEL);
    dma_single_data_para_struct_init(&dma_config);

    dma_config.periph_addr = (uint32_t)&ADC_RDATA(ADC0);
    dma_config.periph_inc = DMA_PERIPH_INCREASE_DISABLE;
    dma_config.memory0_addr = (uint32_t)s_adc_raw;
    dma_config.memory_inc = DMA_MEMORY_INCREASE_ENABLE;
    dma_config.periph_memory_width = DMA_PERIPH_WIDTH_16BIT;
    dma_config.circular_mode = DMA_CIRCULAR_MODE_ENABLE;
    dma_config.direction = DMA_PERIPH_TO_MEMORY;
    dma_config.number = BSP_ADC_INPUT_COUNT;
    dma_config.priority = DMA_PRIORITY_HIGH;

    dma_single_data_mode_init(BSP_ADC_DMA,
                              BSP_ADC_DMA_CHANNEL,
                              &dma_config);
    dma_channel_subperipheral_select(BSP_ADC_DMA,
                                     BSP_ADC_DMA_CHANNEL,
                                     BSP_ADC_DMA_SUBPERIPHERAL);
    dma_channel_enable(BSP_ADC_DMA, BSP_ADC_DMA_CHANNEL);
}

bool bsp_adc_init(void)
{
    rcu_periph_clock_enable(RCU_ADC0);
    adc_gpio_init();
    adc_dma_init();

    /* 12位ADC量程为0~4095，扫描两个规则通道并持续循环转换。 */
    adc_clock_config(ADC_ADCCK_PCLK2_DIV8);
    adc_sync_mode_config(ADC_SYNC_MODE_INDEPENDENT);
    adc_special_function_config(ADC0, ADC_CONTINUOUS_MODE, ENABLE);
    adc_special_function_config(ADC0, ADC_SCAN_MODE, ENABLE);
    adc_data_alignment_config(ADC0, ADC_DATAALIGN_RIGHT);
    adc_resolution_config(ADC0, ADC_RESOLUTION_12B);

    adc_channel_length_config(ADC0, ADC_ROUTINE_CHANNEL, BSP_ADC_INPUT_COUNT);
    adc_routine_channel_config(ADC0,
                               0U,
                               ADC_CHANNEL_10,
                               ADC_SAMPLETIME_144);
    adc_routine_channel_config(ADC0,
                               1U,
                               ADC_CHANNEL_11,
                               ADC_SAMPLETIME_144);

    adc_external_trigger_config(ADC0,
                                ADC_ROUTINE_CHANNEL,
                                EXTERNAL_TRIGGER_DISABLE);
    adc_dma_request_after_last_enable(ADC0);
    adc_dma_mode_enable(ADC0);
    adc_enable(ADC0);
    delay_1ms(1U);
    adc_calibration_enable(ADC0);
    adc_software_trigger_enable(ADC0, ADC_ROUTINE_CHANNEL);

    s_adc_ready = true;
    return true;
}

uint16_t bsp_adc_get_raw(bsp_adc_input_t input)
{
    if ((!s_adc_ready) || (input >= BSP_ADC_INPUT_COUNT)) {
        return 0U;
    }
    return s_adc_raw[input];
}

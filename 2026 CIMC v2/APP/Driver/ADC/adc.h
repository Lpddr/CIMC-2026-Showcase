/*
 * 文件作用：声明CH0、CH1的ADC0连续采样接口。
 * CH0来自PC0/通道10，CH1来自PC1/通道11，采样结果由DMA自动更新。
 */
#ifndef BSP_ADC_H
#define BSP_ADC_H

#include <stdbool.h>
#include <stdint.h>

#define BSP_ADC_MAX_RAW_VALUE        4095U
#define BSP_ADC_REFERENCE_VOLTAGE    3.3f

typedef enum {
    BSP_ADC_INPUT_CH0 = 0,
    BSP_ADC_INPUT_CH1 = 1,
    BSP_ADC_INPUT_COUNT
} bsp_adc_input_t;

bool bsp_adc_init(void);
uint16_t bsp_adc_get_raw(bsp_adc_input_t input);

#endif /* BSP_ADC_H */

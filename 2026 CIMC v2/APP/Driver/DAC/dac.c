/*
 * 文件作用：配置PA4为DAC0_OUT0，并输出0~4095的12位数模转换值。
 * 本层只负责真实硬件输出，不保存业务参数或处理CIMC命令。
 */
#include "dac.h"

#include "gd32f4xx.h"

static bool s_dac_ready;

bool bsp_dac_init(void)
{
    rcu_periph_clock_enable(RCU_GPIOA);
    rcu_periph_clock_enable(RCU_DAC);

    gpio_mode_set(GPIOA, GPIO_MODE_ANALOG, GPIO_PUPD_NONE, GPIO_PIN_4);

    dac_deinit(DAC0);
    dac_trigger_source_config(DAC0, DAC_OUT0, DAC_TRIGGER_SOFTWARE);
    dac_trigger_enable(DAC0, DAC_OUT0);
    dac_wave_mode_config(DAC0, DAC_OUT0, DAC_WAVE_DISABLE);
    dac_output_buffer_enable(DAC0, DAC_OUT0);
    dac_enable(DAC0, DAC_OUT0);

    s_dac_ready = true;
    return bsp_dac_write_raw(0U);
}

bool bsp_dac_write_raw(uint16_t raw)
{
    if ((!s_dac_ready) || (raw > BSP_DAC_MAX_RAW_VALUE)) {
        return false;
    }

    /* 12位右对齐：raw=0约为0V，raw=4095约为参考电压3.3V。 */
    dac_data_set(DAC0, DAC_OUT0, DAC_ALIGN_12B_R, raw);
    dac_software_trigger_enable(DAC0, DAC_OUT0);
    return true;
}

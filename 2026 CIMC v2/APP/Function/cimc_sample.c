/*
 * 文件作用：汇总CH0/CH1片内ADC、CH2/PT100和DAC的业务访问接口。
 * M09开始使用掉电保存的变比和DAC设定值。
 */
#include "cimc_sample.h"

#include "adc.h"
#include "cimc_app.h"
#include "cimc_param.h"
#include "dac.h"
#include "pt100.h"

static float adc_raw_to_voltage(uint16_t raw)
{
    /* 12位ADC共有4096个码，满量程码4095对应参考电压约3.3V。 */
    return ((float)raw * BSP_ADC_REFERENCE_VOLTAGE) /
           (float)BSP_ADC_MAX_RAW_VALUE;
}

bool cimc_sample_init(void)
{
    if (!bsp_adc_init()) {
        return false;
    }
    if (!bsp_dac_init()) {
        return false;
    }
    /* 上电时恢复上一次保存的DAC输出值，形成真正的掉电持久化。 */
    if (!bsp_dac_write_raw(cimc_param_get_dac_raw())) {
        return false;
    }
    return pt100_init();
}

float cimc_get_ch0_value(void)
{
    float voltage = adc_raw_to_voltage(bsp_adc_get_raw(BSP_ADC_INPUT_CH0));

    return voltage * cimc_get_ratio(CIMC_CHANNEL_CH0);
}

float cimc_get_ch1_value(void)
{
    float voltage = adc_raw_to_voltage(bsp_adc_get_raw(BSP_ADC_INPUT_CH1));

    /* CH1必须返回PC1真实ADC回读值，不能直接返回DAC的软件设定值。 */
    return voltage * cimc_get_ratio(CIMC_CHANNEL_CH1);
}

float cimc_get_ch2_value(void)
{
    float temperature;

    /* CH2是PT100温度，不应用CH0/CH1的电压变比。 */
    if (!pt100_read_temperature(&temperature)) {
        /* SPI异常也返回明确故障值，避免协议任务卡死或发送未初始化数据。 */
        return PT100_FAULT_TEMPERATURE_C;
    }
    return temperature;
}

bool cimc_set_dac_raw(uint16_t raw)
{
    uint16_t old_raw = cimc_param_get_dac_raw();

    /* 先更新硬件；Flash保存失败时恢复旧输出，避免RAM、Flash和DAC不一致。 */
    if (!bsp_dac_write_raw(raw)) {
        return false;
    }
    if (!cimc_param_store_dac_raw(raw)) {
        (void)bsp_dac_write_raw(old_raw);
        return false;
    }
    return true;
}

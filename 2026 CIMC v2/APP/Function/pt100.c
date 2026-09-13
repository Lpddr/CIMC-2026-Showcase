/*
 * 文件作用：读取GD30AD3344，并按测试平台标定关系换算PT100温度。
 * 本层保留原始码、电压、电阻和温度四级结果，便于逐级定位测量误差。
 */
#include "pt100.h"

#include "gd30ad3344.h"

#include <math.h>

/* 原工程测试平台的电压到电阻标定关系：R = K * V + B。 */
#define PT100_VOLT_TO_RESISTANCE_K    542.368f
#define PT100_VOLT_TO_RESISTANCE_B    0.361f
#define PT100_OPEN_VOLTAGE_V          0.500f

/* IEC 60751 / Callendar-Van Dusen常用系数；当前使用二次近似。 */
#define PT100_R0_OHM                  100.0f
#define PT100_COEFFICIENT_A           3.9083e-3f
#define PT100_COEFFICIENT_B          (-5.775e-7f)
#define PT100_MIN_RESISTANCE_OHM      18.52f
#define PT100_MAX_RESISTANCE_OHM      390.48f

static bool pt100_resistance_to_temperature(float resistance,
                                             float *temperature)
{
    float ratio;
    float discriminant;

    if ((temperature == 0) ||
        (resistance < PT100_MIN_RESISTANCE_OHM) ||
        (resistance > PT100_MAX_RESISTANCE_OHM)) {
        return false;
    }

    /* 由R=R0(1+A*T+B*T^2)反解温度T。 */
    ratio = resistance / PT100_R0_OHM;
    discriminant = PT100_COEFFICIENT_A * PT100_COEFFICIENT_A -
                   4.0f * PT100_COEFFICIENT_B * (1.0f - ratio);
    if (discriminant < 0.0f) {
        return false;
    }

    *temperature = (-PT100_COEFFICIENT_A + sqrtf(discriminant)) /
                   (2.0f * PT100_COEFFICIENT_B);
    return true;
}

bool pt100_init(void)
{
    return bsp_gd30ad3344_init();
}

bool pt100_read(pt100_sample_t *sample)
{
    if (sample == 0) {
        return false;
    }

    /* AIN0对GND、满量程2.048V；测试板正常电压应低于0.5V。 */
    if (!GD30AD3344_AD_Read(GD30AD3344_MUX_AIN0_GND,
                            GD30AD3344_PGA_2V048,
                            &sample->adc_raw,
                            &sample->voltage)) {
        sample->status = PT100_STATUS_ADC_ERROR;
        return false;
    }

    /* 开路、负电压或超量程统一返回受控故障值，不能继续算出NaN。 */
    if ((sample->voltage < 0.0f) ||
        (sample->voltage > PT100_OPEN_VOLTAGE_V)) {
        sample->resistance = 0.0f;
        sample->temperature = PT100_FAULT_TEMPERATURE_C;
        sample->status = PT100_STATUS_OPEN_OR_RANGE;
        return true;
    }

    sample->resistance = PT100_VOLT_TO_RESISTANCE_K * sample->voltage +
                         PT100_VOLT_TO_RESISTANCE_B;
    if (!pt100_resistance_to_temperature(sample->resistance,
                                         &sample->temperature)) {
        sample->temperature = PT100_FAULT_TEMPERATURE_C;
        sample->status = PT100_STATUS_OPEN_OR_RANGE;
        return true;
    }

    sample->status = PT100_STATUS_OK;
    return true;
}

bool pt100_read_temperature(float *temperature)
{
    pt100_sample_t sample;

    if ((temperature == 0) || !pt100_read(&sample)) {
        return false;
    }

    *temperature = sample.temperature;
    return true;
}

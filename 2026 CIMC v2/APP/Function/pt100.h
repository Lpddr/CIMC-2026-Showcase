/*
 * 文件作用：声明PT100采样和温度换算接口。
 * 数据链为：片外ADC原始码 -> 电压 -> 电阻 -> 摄氏温度。
 */
#ifndef CIMC_PT100_H
#define CIMC_PT100_H

#include <stdbool.h>
#include <stdint.h>

#define PT100_FAULT_TEMPERATURE_C    999.99f

typedef enum {
    PT100_STATUS_OK = 0,
    PT100_STATUS_OPEN_OR_RANGE,
    PT100_STATUS_ADC_ERROR
} pt100_status_t;

typedef struct {
    int16_t adc_raw;
    float voltage;
    float resistance;
    float temperature;
    pt100_status_t status;
} pt100_sample_t;

bool pt100_init(void);
bool pt100_read(pt100_sample_t *sample);
bool pt100_read_temperature(float *temperature);

#endif /* CIMC_PT100_H */

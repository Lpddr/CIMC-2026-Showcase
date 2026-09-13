/*
 * 文件作用：声明CH0、CH1、CH2采样值和DAC控制的业务接口。
 * 本层隔离协议命令与ADC、DAC及PT100具体硬件驱动。
 */
#ifndef CIMC_SAMPLE_H
#define CIMC_SAMPLE_H

#include <stdbool.h>
#include <stdint.h>

bool cimc_sample_init(void);
float cimc_get_ch0_value(void);
float cimc_get_ch1_value(void);
float cimc_get_ch2_value(void);
bool cimc_set_dac_raw(uint16_t raw);

#endif /* CIMC_SAMPLE_H */

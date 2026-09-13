/*
 * 文件作用：声明PA4上DAC0_OUT0的12位输出接口。
 * 输入范围0~4095，对应理想输出电压约0~3.3V。
 */
#ifndef BSP_DAC_H
#define BSP_DAC_H

#include <stdbool.h>
#include <stdint.h>

#define BSP_DAC_MAX_RAW_VALUE    4095U

bool bsp_dac_init(void);
bool bsp_dac_write_raw(uint16_t raw);

#endif /* BSP_DAC_H */

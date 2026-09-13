/*
 * 文件作用：声明CIMC业务层使用的UTC时间接口。
 * 本层负责UTC秒和RTC年月日之间转换，供命令、告警和睡眠模块复用。
 */
#ifndef CIMC_TIME_H
#define CIMC_TIME_H

#include <stdbool.h>
#include <stdint.h>

bool cimc_time_init(void);
bool cimc_time_get_utc(uint32_t *utc);
bool cimc_time_prepare_wakeup(uint16_t seconds);
void cimc_time_stop_wakeup(void);
bool cimc_time_wakeup_happened(void);

bool cimc_set_utc(uint32_t utc);
uint32_t cimc_get_utc(void);
bool cimc_utc_to_string(uint32_t utc, char *out, uint16_t out_size);

#endif /* CIMC_TIME_H */

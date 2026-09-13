/*
 * 文件作用：声明M09参数模块内部接口。
 * 对外业务接口仍放在cimc_app.h；这里提供DAC和告警模块需要的保存入口。
 */
#ifndef CIMC_PARAM_H
#define CIMC_PARAM_H

#include <stdbool.h>
#include <stdint.h>

uint16_t cimc_param_get_dac_raw(void);
bool cimc_param_store_dac_raw(uint16_t raw);

bool cimc_param_set_alarm_mode(uint8_t mode);
uint8_t cimc_param_get_alarm_mode(void);
uint8_t cimc_param_get_alarm_record_count(void);
const char *cimc_param_get_alarm_record(uint8_t index);
bool cimc_param_push_alarm_record(const char *record);
bool cimc_param_clear_alarm_records(void);

#endif /* CIMC_PARAM_H */

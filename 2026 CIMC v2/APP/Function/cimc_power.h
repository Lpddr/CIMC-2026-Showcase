/*
 * 文件作用：声明APP深度睡眠入口。
 * 命令层只触发流程；RTC唤醒、外设停机和恢复由cimc_power.c统一管理。
 */
#ifndef CIMC_POWER_H
#define CIMC_POWER_H

#include <stdbool.h>

bool cimc_power_enter_deep_sleep(void);

#endif /* CIMC_POWER_H */

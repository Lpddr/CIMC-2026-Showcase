/*
 * 文件作用：声明M12告警检测、记录、模式和查询接口。
 * 告警规则属于业务层，不放进ADC驱动或协议解析文件。
 */
#ifndef CIMC_ALARM_H
#define CIMC_ALARM_H

void cimc_alarm_init(void);

#endif /* CIMC_ALARM_H */

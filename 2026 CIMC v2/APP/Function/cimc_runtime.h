/*
 * 文件作用：声明M11协作式调度和自动上报运行接口。
 * 业务命令只改变状态，runtime任务负责按时间真正执行。
 */
#ifndef CIMC_RUNTIME_H
#define CIMC_RUNTIME_H

void cimc_runtime_init(void);
void cimc_runtime_task(void);

#endif /* CIMC_RUNTIME_H */

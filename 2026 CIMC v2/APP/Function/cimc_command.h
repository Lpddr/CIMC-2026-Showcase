/*
 * 文件作用：声明CIMC业务命令入口。
 * 协议服务层只把校验通过的帧交给这里，不直接了解具体业务。
 */
#ifndef CIMC_COMMAND_H
#define CIMC_COMMAND_H

#include "cimc_protocol.h"
#include <stdint.h>

void cimc_command_init(uint16_t device_id);
void cimc_command_handle(const cimc_protocol_frame_t *frame,
                         uint16_t device_id);

#endif /* CIMC_COMMAND_H */

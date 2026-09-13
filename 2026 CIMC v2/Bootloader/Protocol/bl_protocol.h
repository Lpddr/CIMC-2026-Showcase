/*
 * 文件作用：声明Bootloader识别0502/0503升级命令并发送结果的接口。
 */
#ifndef BOOTLOADER_PROTOCOL_H
#define BOOTLOADER_PROTOCOL_H

#include <stdbool.h>
#include <stdint.h>

void bl_protocol_init(void);
bool bl_protocol_poll_prepare(uint16_t device_id);
bool bl_protocol_poll_install(uint16_t device_id);
void bl_protocol_send_prepare_result(uint16_t device_id, bool success);
void bl_protocol_send_install_result(uint16_t device_id, bool success);

#endif /* BOOTLOADER_PROTOCOL_H */

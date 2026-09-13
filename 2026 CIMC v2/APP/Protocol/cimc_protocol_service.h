/*
 * 文件作用：连接USART1-DMA、协议编解码和业务命令层。
 * 本文件只声明通信流程与通用应答接口，不实现具体业务命令。
 */
#ifndef CIMC_PROTOCOL_SERVICE_H
#define CIMC_PROTOCOL_SERVICE_H

#include <stdbool.h>
#include <stdint.h>

/* APP启动时调用一次，清空接收状态并启动DMA。 */
void cimc_protocol_init(void);

/* APP主循环周期调用，判断一批串口数据是否接收完成。 */
void cimc_protocol_task(uint16_t device_id);

void cimc_protocol_service_send_frame(uint16_t id,
                                      uint8_t type,
                                      uint16_t command,
                                      const uint8_t *payload,
                                      uint8_t payload_length);
void cimc_protocol_service_send_error(uint16_t device_id);

/* 告警查询和主动告警按题目要求直接发送纯ASCII文本。 */
void cimc_protocol_service_send_text(const char *text, uint16_t length);

/* 自动上报前检查DMA是否正在收命令，避免RS485半双工收发碰撞。 */
bool cimc_protocol_rx_busy(void);

#endif /* CIMC_PROTOCOL_SERVICE_H */

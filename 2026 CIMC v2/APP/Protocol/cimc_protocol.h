/*
 * 文件作用：声明CIMC协议帧、解析状态和稳定的编解码接口。
 * DMA接收流程实现在cimc_protocol_service.c，业务命令实现在cimc_command.c。
 */
#ifndef CIMC_PROTOCOL_H
#define CIMC_PROTOCOL_H

#include <stdint.h>

#include "cimc_protocol_defs.h"

/* M04只允许64字节内容，避免接收长度被破坏后写越界。 */
#define CIMC_PROTOCOL_MAX_PAYLOAD_SIZE       64U
#define CIMC_PROTOCOL_MAX_BINARY_SIZE        \
    (CIMC_FRAME_FIXED_BINARY_SIZE + CIMC_PROTOCOL_MAX_PAYLOAD_SIZE)
#define CIMC_PROTOCOL_MAX_ASCII_SIZE         \
    (CIMC_PROTOCOL_MAX_BINARY_SIZE * CIMC_ASCII_CHARS_PER_BINARY_BYTE)
//设备ID、帧类型、命令和内容。
typedef struct {
    uint16_t id;
    uint8_t type;
    uint16_t command;
    uint8_t payload_length;
    uint8_t version;
    uint8_t payload[CIMC_PROTOCOL_MAX_PAYLOAD_SIZE];
} cimc_protocol_frame_t;

/* 返回明确错误类型，便于调试时定位是格式、版本还是CRC问题。 */
typedef enum {
    CIMC_PROTOCOL_OK = 0,
    CIMC_PROTOCOL_ERROR_ARGUMENT,
    CIMC_PROTOCOL_ERROR_ASCII_LENGTH,
    CIMC_PROTOCOL_ERROR_ASCII_CHARACTER,
    CIMC_PROTOCOL_ERROR_BINARY_LENGTH,
    CIMC_PROTOCOL_ERROR_FRAME_HEAD,
    CIMC_PROTOCOL_ERROR_FRAME_TAIL,
    CIMC_PROTOCOL_ERROR_PAYLOAD_LENGTH,
    CIMC_PROTOCOL_ERROR_VERSION,
    CIMC_PROTOCOL_ERROR_CRC,
    CIMC_PROTOCOL_NOT_FOR_THIS_DEVICE,
    CIMC_PROTOCOL_ERROR_FRAME_TYPE,
    CIMC_PROTOCOL_ERROR_COMMAND
} cimc_protocol_status_t;

uint16_t cimc_protocol_crc16_modbus(const uint8_t *data, uint16_t length);

cimc_protocol_status_t cimc_protocol_parse_ascii(
    const uint8_t *ascii,
    uint16_t ascii_length,
    uint16_t device_id,
    cimc_protocol_frame_t *frame);

cimc_protocol_status_t cimc_protocol_build_ascii(
    uint16_t id,
    uint8_t type,
    uint16_t command,
    const uint8_t *payload,
    uint8_t payload_length,
    uint8_t *ascii,
    uint16_t ascii_capacity,
    uint16_t *ascii_length);

void cimc_protocol_init(void);
void cimc_protocol_task(uint16_t device_id);

#endif /* CIMC_PROTOCOL_H */

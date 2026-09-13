/*
 * 文件作用：在Bootloader阶段解析0502/0503命令，并发送对应成功或错误帧。
 * 固件本体是裸bin字节流；接收完成后0503再恢复为普通CIMC协议帧。
 */
#include "bl_protocol.h"

#include "usart.h"

#define BL_PROTOCOL_ASCII_LENGTH          26U
#define BL_PROTOCOL_BINARY_LENGTH         13U
#define BL_PROTOCOL_HEAD                  0xA5B6U
#define BL_PROTOCOL_TAIL                  0xB6A5U
#define BL_PROTOCOL_COMMAND_TYPE          0x01U
#define BL_PROTOCOL_RESPONSE_TYPE         0x02U
#define BL_PROTOCOL_ERROR_TYPE            0xFFU
#define BL_PROTOCOL_PREPARE_COMMAND       0x0502U
#define BL_PROTOCOL_INSTALL_COMMAND       0x0503U
#define BL_PROTOCOL_VERSION               0x02U
#define BL_PROTOCOL_OK                    0xFFU

static uint32_t s_previous_rx_length;
static uint8_t s_rx_idle_checks;

static uint8_t hex_to_nibble(uint8_t value)
{
    if ((value >= (uint8_t)'0') && (value <= (uint8_t)'9')) {
        return (uint8_t)(value - (uint8_t)'0');
    }
    if ((value >= (uint8_t)'A') && (value <= (uint8_t)'F')) {
        return (uint8_t)(value - (uint8_t)'A' + 10U);
    }
    if ((value >= (uint8_t)'a') && (value <= (uint8_t)'f')) {
        return (uint8_t)(value - (uint8_t)'a' + 10U);
    }
    return 0xFFU;
}

static uint16_t get_u16_be(const uint8_t *data)
{
    return (uint16_t)(((uint16_t)data[0] << 8U) | data[1]);
}

static void put_u16_be(uint8_t *data, uint16_t value)
{
    data[0] = (uint8_t)(value >> 8U);
    data[1] = (uint8_t)value;
}

static uint16_t bytes_to_ascii(const uint8_t *binary,
                               uint16_t binary_length,
                               uint8_t *ascii)
{
    static const uint8_t hex[] = "0123456789ABCDEF";
    uint16_t index;

    for (index = 0U; index < binary_length; index++) {
        ascii[index * 2U] = hex[binary[index] >> 4U];
        ascii[index * 2U + 1U] = hex[binary[index] & 0x0FU];
    }
    return (uint16_t)(binary_length * 2U);
}

static uint16_t crc16_modbus(const uint8_t *data, uint16_t length)
{
    uint16_t crc = 0xFFFFU;
    uint16_t index;
    uint8_t bit;

    for (index = 0U; index < length; index++) {
        crc ^= data[index];
        for (bit = 0U; bit < 8U; bit++) {
            if ((crc & 1U) != 0U) {
                crc = (uint16_t)((crc >> 1U) ^ 0xA001U);
            } else {
                crc = (uint16_t)(crc >> 1U);
            }
        }
    }
    return crc;
}

static bool is_command_frame(const uint8_t *ascii,
                             uint16_t ascii_length,
                             uint16_t device_id,
                             uint16_t command)
{
    uint8_t frame[BL_PROTOCOL_BINARY_LENGTH];
    uint16_t index;
    uint8_t high;
    uint8_t low;

    if (ascii_length != BL_PROTOCOL_ASCII_LENGTH) {
        return false;
    }

    for (index = 0U; index < BL_PROTOCOL_BINARY_LENGTH; index++) {
        high = hex_to_nibble(ascii[index * 2U]);
        low = hex_to_nibble(ascii[index * 2U + 1U]);
        if ((high == 0xFFU) || (low == 0xFFU)) {
            return false;
        }
        frame[index] = (uint8_t)((high << 4U) | low);
    }

    /* 依次校验帧界、设备ID、命令类型、命令码、空Payload、版本和CRC。 */
    if ((get_u16_be(&frame[0]) != BL_PROTOCOL_HEAD) ||
        (get_u16_be(&frame[2]) != device_id) ||
        (frame[4] != BL_PROTOCOL_COMMAND_TYPE) ||
        (get_u16_be(&frame[5]) != command) ||
        (frame[7] != 0U) ||
        (frame[8] != BL_PROTOCOL_VERSION) ||
        (get_u16_be(&frame[11]) != BL_PROTOCOL_TAIL)) {
        return false;
    }

    return get_u16_be(&frame[9]) == crc16_modbus(frame, 9U);
}

void bl_protocol_init(void)
{
    s_previous_rx_length = 0UL;
    s_rx_idle_checks = 0U;
    bl_usart1_dma_rearm();
}

static bool poll_command(uint16_t device_id, uint16_t command)
{
    uint32_t current_length = bl_usart1_dma_received_len();
    bool valid;

    if (current_length == 0UL) {
        s_previous_rx_length = 0UL;
        s_rx_idle_checks = 0U;
        return false;
    }
    if (current_length >= BL_RS485_RX_BUFFER_SIZE) {
        bl_usart1_dma_rearm();
        s_previous_rx_length = 0UL;
        s_rx_idle_checks = 0U;
        return false;
    }
    if (current_length != s_previous_rx_length) {
        s_previous_rx_length = current_length;
        s_rx_idle_checks = 0U;
        return false;
    }

    /* 主流程每10 ms调用；连续两次长度不变后再解析，避免读到半帧。 */
    s_rx_idle_checks++;
    if (s_rx_idle_checks < 2U) {
        return false;
    }

    valid = is_command_frame(bl_usart1_rxbuffer,
                             (uint16_t)current_length,
                             device_id,
                             command);
    bl_usart1_dma_rearm();
    s_previous_rx_length = 0UL;
    s_rx_idle_checks = 0U;
    return valid;
}

static void send_command_result(uint16_t device_id,
                                uint16_t command,
                                bool success)
{
    uint8_t frame[14U];
    uint8_t ascii[28U];
    uint16_t payload_length = success ? 1U : 0U;
    uint16_t crc_offset = (uint16_t)(9U + payload_length);
    uint16_t frame_length = (uint16_t)(13U + payload_length);
    uint16_t ascii_length;
    uint16_t crc;

    /* 成功帧携带FF；失败帧使用错误类型且无Payload，与APP侧应答规则一致。 */
    put_u16_be(&frame[0], BL_PROTOCOL_HEAD);
    put_u16_be(&frame[2], device_id);
    frame[4] = success ? BL_PROTOCOL_RESPONSE_TYPE : BL_PROTOCOL_ERROR_TYPE;
    put_u16_be(&frame[5], command);
    frame[7] = (uint8_t)payload_length;
    frame[8] = BL_PROTOCOL_VERSION;
    if (success) {
        frame[9] = BL_PROTOCOL_OK;
    }

    crc = crc16_modbus(frame, crc_offset);
    put_u16_be(&frame[crc_offset], crc);
    put_u16_be(&frame[crc_offset + 2U], BL_PROTOCOL_TAIL);
    ascii_length = bytes_to_ascii(frame, frame_length, ascii);
    bl_usart1_send_data(ascii, ascii_length);
}

bool bl_protocol_poll_prepare(uint16_t device_id)
{
    return poll_command(device_id, BL_PROTOCOL_PREPARE_COMMAND);
}

bool bl_protocol_poll_install(uint16_t device_id)
{
    return poll_command(device_id, BL_PROTOCOL_INSTALL_COMMAND);
}

void bl_protocol_send_prepare_result(uint16_t device_id, bool success)
{
    send_command_result(device_id, BL_PROTOCOL_PREPARE_COMMAND, success);
}

void bl_protocol_send_install_result(uint16_t device_id, bool success)
{
    send_command_result(device_id, BL_PROTOCOL_INSTALL_COMMAND, success);
}

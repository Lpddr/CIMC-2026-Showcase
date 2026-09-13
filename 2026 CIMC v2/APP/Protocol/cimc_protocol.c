/*
 * 文件作用：实现稳定的CIMC协议编解码算法。
 * 只负责大端、ASCII、CRC、帧解析和组帧，不直接操作DMA或执行业务命令。
 */
#include "cimc_protocol.h"

#include <string.h>

/* ---------- 多字节大端转换：协议线上高字节在前 ---------- */

static uint16_t get_u16_be(const uint8_t *data)
{
    /* 例如数组12 34被还原为16位数0x1234。 */
    return (uint16_t)(((uint16_t)data[0] << 8U) | data[1]);
}

static void put_u16_be(uint8_t *data, uint16_t value)
{
    data[0] = (uint8_t)(value >> 8U);
    data[1] = (uint8_t)value;
}

/* ---------- ASCII十六进制与二进制互转 ---------- */

static uint8_t ascii_to_nibble(uint8_t ascii)
{
    if ((ascii >= (uint8_t)'0') && (ascii <= (uint8_t)'9')) {
        return (uint8_t)(ascii - (uint8_t)'0');
    }
    if ((ascii >= (uint8_t)'A') && (ascii <= (uint8_t)'F')) {
        return (uint8_t)(ascii - (uint8_t)'A' + 10U);
    }
    if ((ascii >= (uint8_t)'a') && (ascii <= (uint8_t)'f')) {
        return (uint8_t)(ascii - (uint8_t)'a' + 10U);
    }
    /* 0xFF不可能是合法半字节，用它表示“字符非法”。 */
    return 0xFFU;
}

static cimc_protocol_status_t ascii_to_binary(
    const uint8_t *ascii,
    uint16_t ascii_length,
    uint8_t *binary,
    uint16_t *binary_length)
{
    uint16_t index;

    /* 一个二进制字节必须由两个ASCII字符表示，所以长度必须为偶数。 */
    if ((ascii_length & 1U) != 0U) {
        return CIMC_PROTOCOL_ERROR_ASCII_LENGTH;
    }
    if ((ascii_length == 0U) ||
        (ascii_length > CIMC_PROTOCOL_MAX_ASCII_SIZE)) {
        return CIMC_PROTOCOL_ERROR_ASCII_LENGTH;
    }

    for (index = 0U; index < (ascii_length / 2U); index++) {
        uint8_t high = ascii_to_nibble(ascii[index * 2U]);
        uint8_t low = ascii_to_nibble(ascii[(index * 2U) + 1U]);

        if ((high == 0xFFU) || (low == 0xFFU)) {
            return CIMC_PROTOCOL_ERROR_ASCII_CHARACTER;
        }
        /* 两个ASCII字符合成一个真实字节，例如'A'+'5'得到0xA5。 */
        binary[index] = (uint8_t)((high << 4U) | low);
    }

    *binary_length = ascii_length / 2U;
    return CIMC_PROTOCOL_OK;
}

static void binary_to_ascii(
    const uint8_t *binary,
    uint16_t binary_length,
    uint8_t *ascii)
{
    /* 查表保证发送端始终输出大写0~9、A~F。 */
    static const uint8_t hex_table[] = "0123456789ABCDEF";
    uint16_t index;

    for (index = 0U; index < binary_length; index++) {
        ascii[index * 2U] = hex_table[binary[index] >> 4U];
        ascii[(index * 2U) + 1U] = hex_table[binary[index] & 0x0FU];
    }
}

/* ---------- CRC16-Modbus：检查传输数据是否被破坏 ---------- */

uint16_t cimc_protocol_crc16_modbus(const uint8_t *data, uint16_t length)
{
    uint16_t crc = CIMC_CRC16_INITIAL_VALUE;
    uint16_t index;
    uint8_t bit;

    if (data == 0) {
        return crc;
    }

    for (index = 0U; index < length; index++) {
        crc ^= data[index];
        for (bit = 0U; bit < 8U; bit++) {
            if ((crc & 1U) != 0U) {
                crc = (uint16_t)((crc >> 1U) ^ CIMC_CRC16_POLYNOMIAL);
            } else {
                crc = (uint16_t)(crc >> 1U);
            }
        }
    }
    return crc;
}

/* ---------- 接收解析：只负责判断帧是否合法并提取字段 ---------- */

cimc_protocol_status_t cimc_protocol_parse_ascii(
    const uint8_t *ascii,
    uint16_t ascii_length,
    uint16_t device_id,
    cimc_protocol_frame_t *frame)
{
    uint8_t binary[CIMC_PROTOCOL_MAX_BINARY_SIZE];
    uint16_t binary_length = 0U;
    uint16_t expected_length;
    uint16_t received_crc;
    uint16_t calculated_crc;
    cimc_protocol_status_t status;

    if ((ascii == 0) || (frame == 0)) {
        return CIMC_PROTOCOL_ERROR_ARGUMENT;
    }

    /* 第一步：把线上ASCII字符恢复成参与协议和CRC的二进制字节。 */
    status = ascii_to_binary(ascii, ascii_length, binary, &binary_length);
    if (status != CIMC_PROTOCOL_OK) {
        return status;
    }

    /* 第二步：先保证固定字段存在，再读取帧头、帧尾和其他位置。 */
    if (binary_length < CIMC_FRAME_FIXED_BINARY_SIZE) {
        return CIMC_PROTOCOL_ERROR_BINARY_LENGTH;
    }
    if (get_u16_be(&binary[0]) != CIMC_FRAME_HEAD) {
        return CIMC_PROTOCOL_ERROR_FRAME_HEAD;
    }
    if (get_u16_be(&binary[binary_length - 2U]) != CIMC_FRAME_TAIL) {
        return CIMC_PROTOCOL_ERROR_FRAME_TAIL;
    }

    /* 第三步：按固定偏移提取字段，此时还不会执行业务命令。 */
    frame->id = get_u16_be(&binary[2]);
    frame->type = binary[4];
    frame->command = get_u16_be(&binary[5]);
    frame->payload_length = binary[7];
    frame->version = binary[8];

    /* 第四步：外部长度不可信，必须限制容量并核对实际总长度。 */
    if (frame->payload_length > CIMC_PROTOCOL_MAX_PAYLOAD_SIZE) {
        return CIMC_PROTOCOL_ERROR_PAYLOAD_LENGTH;
    }

    expected_length = (uint16_t)(CIMC_FRAME_FIXED_BINARY_SIZE +
                                 frame->payload_length);
    if (binary_length != expected_length) {
        return CIMC_PROTOCOL_ERROR_PAYLOAD_LENGTH;
    }
    if (frame->version != CIMC_PROTOCOL_VERSION) {
        return CIMC_PROTOCOL_ERROR_VERSION;
    }

    /* 第五步：对帧头到payload末尾重新计算CRC并比较。 */
    received_crc = get_u16_be(&binary[9U + frame->payload_length]);
    calculated_crc = cimc_protocol_crc16_modbus(
        binary, (uint16_t)(9U + frame->payload_length));
    if (received_crc != calculated_crc) {
        return CIMC_PROTOCOL_ERROR_CRC;
    }

    if (frame->payload_length > 0U) {
        memcpy(frame->payload, &binary[9], frame->payload_length);
    }

    /* 不是本机ID也不是广播ID时必须静默，避免多节点同时抢占总线。 */
    if ((frame->id != device_id) &&
        (frame->id != CIMC_DEVICE_ID_BROADCAST)) {
        return CIMC_PROTOCOL_NOT_FOR_THIS_DEVICE;
    }

    return CIMC_PROTOCOL_OK;
}

/* ---------- 发送组帧：把业务字段封装为线上ASCII ---------- */

cimc_protocol_status_t cimc_protocol_build_ascii(
    uint16_t id,
    uint8_t type,
    uint16_t command,
    const uint8_t *payload,
    uint8_t payload_length,
    uint8_t *ascii,
    uint16_t ascii_capacity,
    uint16_t *ascii_length)
{
    uint8_t binary[CIMC_PROTOCOL_MAX_BINARY_SIZE];
    uint16_t binary_length;
    uint16_t required_ascii_length;
    uint16_t crc;
    uint16_t position = 0U;

    if ((ascii == 0) || (ascii_length == 0) ||
        ((payload_length > 0U) && (payload == 0))) {
        return CIMC_PROTOCOL_ERROR_ARGUMENT;
    }
    if (payload_length > CIMC_PROTOCOL_MAX_PAYLOAD_SIZE) {
        return CIMC_PROTOCOL_ERROR_PAYLOAD_LENGTH;
    }

    /* 提前计算输出空间，容量不足就停止，避免写出数组边界。 */
    binary_length = (uint16_t)(CIMC_FRAME_FIXED_BINARY_SIZE + payload_length);
    required_ascii_length = (uint16_t)(binary_length *
                                       CIMC_ASCII_CHARS_PER_BINARY_BYTE);
    if (ascii_capacity < required_ascii_length) {
        return CIMC_PROTOCOL_ERROR_ASCII_LENGTH;
    }

    /* 所有多字节字段统一按大端写入，避免MCU端序影响线上格式。 */
    put_u16_be(&binary[position], CIMC_FRAME_HEAD);
    position += 2U;
    put_u16_be(&binary[position], id);
    position += 2U;
    binary[position++] = type;
    put_u16_be(&binary[position], command);
    position += 2U;
    binary[position++] = payload_length;
    binary[position++] = CIMC_PROTOCOL_VERSION;

    if (payload_length > 0U) {
        memcpy(&binary[position], payload, payload_length);
        position = (uint16_t)(position + payload_length);
    }

    /* CRC只覆盖帧头到payload末尾，不包含CRC本身和帧尾。 */
    crc = cimc_protocol_crc16_modbus(binary, position);
    put_u16_be(&binary[position], crc);
    position += 2U;
    put_u16_be(&binary[position], CIMC_FRAME_TAIL);
    position += 2U;

    binary_to_ascii(binary, position, ascii);
    *ascii_length = (uint16_t)(position * CIMC_ASCII_CHARS_PER_BINARY_BYTE);
    return CIMC_PROTOCOL_OK;
}

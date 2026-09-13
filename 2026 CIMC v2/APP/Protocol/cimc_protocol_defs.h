#ifndef CIMC_PROTOCOL_DEFS_H
#define CIMC_PROTOCOL_DEFS_H

#include <stdint.h>

/*
 * Scoring communication interface (fixed by M00):
 *   USART1, PD5=TX, PD6=RX, PE8=RS485 direction control
 *   19200 baud, 8 data bits, 1 stop bit, no parity
 *   Each binary byte is transmitted as two ASCII hexadecimal characters.
 */
#define CIMC_RS485_DEFAULT_BAUD             19200UL
#define CIMC_RS485_DATA_BITS                8U
#define CIMC_RS485_STOP_BITS                1U
#define CIMC_RS485_PARITY_NONE              0U

/* Frame constants and fixed field sizes. */
#define CIMC_FRAME_HEAD                     0xA5B6U
#define CIMC_FRAME_TAIL                     0xB6A5U
#define CIMC_PROTOCOL_VERSION               0x02U
#define CIMC_FRAME_FIXED_BINARY_SIZE        13U
#define CIMC_ASCII_CHARS_PER_BINARY_BYTE    2U

#define CIMC_FRAME_TYPE_COMMAND             0x01U
#define CIMC_FRAME_TYPE_RESPONSE            0x02U
#define CIMC_FRAME_TYPE_HEARTBEAT           0x05U
#define CIMC_FRAME_TYPE_ERROR               0xFFU

#define CIMC_DEVICE_ID_MIN                  0x0001U
#define CIMC_DEVICE_ID_MAX                  0xFFFEU
#define CIMC_DEVICE_ID_BROADCAST            0xFFFFU

#define CIMC_CMD_HEARTBEAT_REQUEST          0xFFFFU
#define CIMC_CMD_HEARTBEAT_RESPONSE         0x8888U
#define CIMC_CMD_ERROR                      0xEEEEU
#define CIMC_RESPONSE_OK                    0xFFU

/* System management commands (module 0x01). */
#define CIMC_CMD_REBOOT                     0x0101U
#define CIMC_CMD_GET_FIRMWARE_VERSION       0x0104U
#define CIMC_CMD_SET_UTC                    0x0105U
#define CIMC_CMD_GET_UTC                    0x0106U
#define CIMC_CMD_GET_DEVICE_ID              0x0111U
#define CIMC_CMD_GET_BAUD_CODE              0x0112U
#define CIMC_CMD_SET_DEVICE_ID              0x01A1U
#define CIMC_CMD_SET_BAUD_CODE              0x01A2U

/* Data acquisition commands (module 0x02). */
#define CIMC_CMD_GET_CH0                    0x0201U
#define CIMC_CMD_GET_CH1                    0x0202U
#define CIMC_CMD_GET_CH2                    0x0221U
#define CIMC_CMD_SET_CH0_RATIO              0x0241U
#define CIMC_CMD_SET_CH1_RATIO              0x0242U
#define CIMC_CMD_SET_REPORT_INTERVAL        0x0261U

/* Control commands (module 0x03). */
#define CIMC_CMD_SET_DAC                    0x0301U
#define CIMC_CMD_START_AUTO_REPORT          0x0302U
#define CIMC_CMD_STOP_AUTO_REPORT           0x0303U
#define CIMC_CMD_ENTER_DEEP_SLEEP           0x03AAU

/* Parameter commands (module 0x04). */
#define CIMC_CMD_GET_THRESHOLDS             0x0400U
#define CIMC_CMD_GET_CH0_THRESHOLD          0x0401U
#define CIMC_CMD_GET_CH1_THRESHOLD          0x0402U
#define CIMC_CMD_GET_CH2_THRESHOLD          0x0403U
#define CIMC_CMD_SET_CH0_THRESHOLD          0x0411U
#define CIMC_CMD_SET_CH1_THRESHOLD          0x0412U
#define CIMC_CMD_SET_CH2_THRESHOLD          0x0413U

/* Firmware upgrade commands (module 0x05). */
#define CIMC_CMD_ENTER_BOOTLOADER            0x0501U
#define CIMC_CMD_PREPARE_FIRMWARE_TRANSFER   0x0502U
#define CIMC_CMD_INSTALL_FIRMWARE             0x0503U

/* Alarm commands (module 0x06). */
#define CIMC_CMD_SET_ALARM_MODE              0x0601U
#define CIMC_CMD_GET_ALARM_RECORDS           0x0602U
#define CIMC_CMD_CLEAR_ALARM_RECORDS         0x0603U

/* Baud-rate mapping values carried by the protocol. */
#define CIMC_BAUD_CODE_4800                  0x11U
#define CIMC_BAUD_CODE_9600                  0x12U
#define CIMC_BAUD_CODE_19200                 0x13U
#define CIMC_BAUD_CODE_115200                0x14U
#define CIMC_BAUD_CODE_DEFAULT               CIMC_BAUD_CODE_19200

/* Auto-report interval codes. */
#define CIMC_REPORT_INTERVAL_CODE_1S         0x01U
#define CIMC_REPORT_INTERVAL_CODE_3S         0x02U
#define CIMC_REPORT_INTERVAL_CODE_5S         0x03U

/* Alarm reporting modes. */
#define CIMC_ALARM_MODE_ACTIVE               0x01U
#define CIMC_ALARM_MODE_PASSIVE              0x02U

/* CRC-16/Modbus: calculate from frame head through the final payload byte. */
#define CIMC_CRC16_INITIAL_VALUE             0xFFFFU
#define CIMC_CRC16_POLYNOMIAL                0xA001U

/* The firmware file starts with these four bytes, in this exact order. */
#define CIMC_FIRMWARE_MAGIC_SIZE             4U
#define CIMC_FIRMWARE_MAGIC_BYTE_0           0x5AU
#define CIMC_FIRMWARE_MAGIC_BYTE_1           0xA5U
#define CIMC_FIRMWARE_MAGIC_BYTE_2           0xC3U
#define CIMC_FIRMWARE_MAGIC_BYTE_3           0x3CU

/* Scoring and startup timing limits. */
#define CIMC_COMMAND_RESPONSE_TIMEOUT_MS     2000UL
#define CIMC_COMMAND_MAX_RETRY_COUNT         2U
#define CIMC_HEARTBEAT_WAIT_MS               15000UL
#define CIMC_REBOOT_WAIT_MS                  12000UL
#define CIMC_WAKEUP_WAIT_MS                  20000UL
#define CIMC_BOOT_NORMAL_WAIT_MS             5000UL
#define CIMC_BOOT_UPGRADE_COMMAND_WAIT_MS    10000UL

#endif /* CIMC_PROTOCOL_DEFS_H */

/*
 * 文件作用：接收0502后的裸bin并暂存APP2；收到0503后校验并安装到APP1。
 * 只有APP2大小、CRC32和向量表全部有效，M16才允许擦除当前APP1。
 */
#include "bl_upgrade.h"

#include "bl_flash.h"
#include "bl_core.h"
#include "bl_param.h"
#include "bl_partition.h"
#include "systick.h"
#include "usart.h"

#include <string.h>

#define BL_FIRMWARE_MAGIC_SIZE             4UL
#define BL_FIRMWARE_MIN_TOTAL_SIZE         12UL
#define BL_FIRST_DATA_TIMEOUT_MS           3000UL
#define BL_RX_STABLE_TIME_MS               10UL
#define BL_RX_END_IDLE_TIME_MS             1000UL
/* 4800 baud发送接近128 KiB约需4.6分钟，因此总超时保留到5分钟。 */
#define BL_RX_TOTAL_TIMEOUT_MS             300000UL
#define BL_SRAM_START_ADDR                 0x20000000UL
#define BL_SRAM_END_ADDR                   0x20020000UL

static const uint8_t s_firmware_magic[BL_FIRMWARE_MAGIC_SIZE] = {
    0x5AU, 0xA5U, 0xC3U, 0x3CU
};

/* DMA缓冲区会被下一批数据覆盖，因此先复制到独立RAM快照再写Flash。 */
static uint8_t s_firmware_chunk[BL_RS485_RX_BUFFER_SIZE];

static bool store_dma_chunk(uint32_t *write_address,
                            uint32_t *total_length,
                            uint32_t length,
                            uint32_t *error_code)
{
    if (length == 0UL) {
        return true;
    }
    if ((length > BL_TEMP_SIZE) ||
        (*total_length > (BL_TEMP_SIZE - length))) {
        *error_code = BL_ERR_FIRMWARE_TOO_LARGE;
        return false;
    }

    memcpy(s_firmware_chunk, bl_usart1_rxbuffer, length);
    /* 先重装DMA，让硬件尽快接收下一片；当前片由RAM快照保护。 */
    bl_usart1_dma_rearm();

    if (!bl_flash_program_and_verify(*write_address,
                                     s_firmware_chunk,
                                     length)) {
        *error_code = BL_ERR_COPY_FAILED;
        return false;
    }

    *write_address += length;
    *total_length += length;
    return true;
}

static bool receive_firmware_to_temp(uint32_t *total_length,
                                     uint32_t *error_code)
{
    uint32_t write_address = BL_TEMP_START_ADDR;
    uint32_t elapsed_ms = 0UL;
    uint32_t first_wait_ms = 0UL;
    uint32_t idle_ms = 0UL;
    uint32_t stable_ms = 0UL;
    uint32_t previous_length = 0UL;
    uint32_t current_length;

    *total_length = 0UL;
    /* 0502解析结束时DMA已经重新装载；先保留它，避免擦TEMP期间到达的数据被清掉。 */
    if (!bl_flash_erase_range(BL_TEMP_START_ADDR, BL_TEMP_SIZE)) {
        *error_code = BL_ERR_COPY_FAILED;
        return false;
    }

    /* 上位机按题目约500 ms后开始发bin；DMA可在CPU擦除Flash期间继续接收。 */
    while (elapsed_ms < BL_RX_TOTAL_TIMEOUT_MS) {
        current_length = bl_usart1_dma_received_len();

        if (current_length != previous_length) {
            previous_length = current_length;
            stable_ms = 0UL;
            idle_ms = 0UL;
            first_wait_ms = 0UL;
        } else if (current_length > 0UL) {
            stable_ms++;
        } else if (*total_length > 0UL) {
            idle_ms++;
        }

        /* DMA装满256字节立即保存；最后不足256字节的一段安静10 ms后保存。 */
        if ((current_length >= BL_RS485_RX_BUFFER_SIZE) ||
            ((current_length > 0UL) &&
             (stable_ms >= BL_RX_STABLE_TIME_MS))) {
            if (!store_dma_chunk(&write_address,
                                 total_length,
                                 current_length,
                                 error_code)) {
                return false;
            }
            previous_length = 0UL;
            stable_ms = 0UL;
            idle_ms = 0UL;
        }

        if ((*total_length == 0UL) && (current_length == 0UL)) {
            first_wait_ms++;
            if (first_wait_ms >= BL_FIRST_DATA_TIMEOUT_MS) {
                *error_code = BL_ERR_COPY_FAILED;
                return false;
            }
        }

        /* 题目没有END帧：收到过数据并持续空闲约1秒，就认为bin发送结束。 */
        if ((*total_length > 0UL) && (current_length == 0UL) &&
            (idle_ms >= BL_RX_END_IDLE_TIME_MS)) {
            return true;
        }

        delay_1ms(1UL);
        elapsed_ms++;
    }

    *error_code = BL_ERR_COPY_FAILED;
    return false;
}

bool bl_upgrade_receive_to_app2(uint32_t *app_size,
                                uint32_t *app_crc32,
                                uint32_t *error_code)
{
    uint32_t firmware_length;

    if ((app_size == 0) || (app_crc32 == 0) || (error_code == 0)) {
        return false;
    }

    *app_size = 0UL;
    *app_crc32 = 0UL;
    *error_code = BL_ERR_NONE;

    if (!receive_firmware_to_temp(&firmware_length, error_code)) {
        return false;
    }

    /* bin前4字节只作为传输魔术字，不属于最终APP镜像。 */
    if ((firmware_length < BL_FIRMWARE_MIN_TOTAL_SIZE) ||
        (memcmp((const void *)(uintptr_t)BL_TEMP_START_ADDR,
                s_firmware_magic,
                BL_FIRMWARE_MAGIC_SIZE) != 0)) {
        *error_code = BL_ERR_FIRMWARE_MAGIC_INVALID;
        return false;
    }

    *app_size = firmware_length - BL_FIRMWARE_MAGIC_SIZE;
    if (*app_size > BL_APP2_SIZE) {
        *error_code = BL_ERR_FIRMWARE_TOO_LARGE;
        return false;
    }

    /* 魔术字通过后才允许擦APP2；当前运行区APP1始终不动。 */
    if (!bl_flash_erase_range(BL_APP2_START_ADDR, *app_size) ||
        !bl_flash_copy_and_verify(BL_APP2_START_ADDR,
                                  BL_TEMP_START_ADDR + BL_FIRMWARE_MAGIC_SIZE,
                                  *app_size)) {
        *error_code = BL_ERR_COPY_FAILED;
        return false;
    }

    *app_crc32 = bl_flash_crc32(BL_APP2_START_ADDR, *app_size);
    return true;
}

bool bl_upgrade_validate_app2(uint32_t app_size,
                              uint32_t expected_crc32,
                              uint32_t *error_code)
{
    uint32_t app_msp;
    uint32_t reset_handler;
    uint32_t reset_address;

    if (error_code == 0) {
        return false;
    }
    *error_code = BL_ERR_NONE;

    if ((app_size < 8UL) || (app_size > BL_APP2_SIZE) ||
        (app_size > BL_APP1_SIZE)) {
        *error_code = BL_ERR_APP2_INVALID;
        return false;
    }
    if (bl_flash_crc32(BL_APP2_START_ADDR, app_size) != expected_crc32) {
        *error_code = BL_ERR_FIRMWARE_CRC_INVALID;
        return false;
    }

    app_msp = *(volatile uint32_t *)BL_APP2_START_ADDR;
    reset_handler = *(volatile uint32_t *)(BL_APP2_START_ADDR + 4UL);
    reset_address = reset_handler & ~1UL;

    /* APP2只是存放位置，镜像最终在APP1运行，所以复位地址必须落在APP1镜像范围。 */
    if ((app_msp == 0xFFFFFFFFUL) ||
        (app_msp < BL_SRAM_START_ADDR) ||
        (app_msp > BL_SRAM_END_ADDR) ||
        ((app_msp & 0x7UL) != 0UL) ||
        (reset_handler == 0xFFFFFFFFUL) ||
        ((reset_handler & 0x1UL) == 0UL) ||
        (reset_address < BL_APP1_START_ADDR) ||
        (reset_address >= (BL_APP1_START_ADDR + app_size))) {
        *error_code = BL_ERR_APP2_INVALID;
        return false;
    }
    return true;
}

bool bl_upgrade_install_app2(uint32_t app_size,
                             uint32_t expected_crc32,
                             uint32_t *error_code)
{
    if (error_code == 0) {
        return false;
    }
    *error_code = BL_ERR_NONE;

    /* APP1一旦开始擦除就不能回退，因此调用者必须先完成APP2预校验。 */
    if (!bl_flash_erase_range(BL_APP1_START_ADDR, app_size) ||
        !bl_flash_copy_and_verify(BL_APP1_START_ADDR,
                                  BL_APP2_START_ADDR,
                                  app_size)) {
        *error_code = BL_ERR_COPY_FAILED;
        return false;
    }
    if (bl_flash_crc32(BL_APP1_START_ADDR, app_size) != expected_crc32) {
        *error_code = BL_ERR_FIRMWARE_CRC_INVALID;
        return false;
    }
    if (bl_is_app1_vector_valid() == 0U) {
        *error_code = BL_ERR_APP1_INVALID;
        return false;
    }
    return true;
}

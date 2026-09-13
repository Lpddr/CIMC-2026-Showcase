/*
 * 文件作用：封装Bootloader对片内Flash的安全操作。
 * 每次写入都检查FMC返回值并回读；搬运使用256字节RAM缓冲，避免直接边读边写Flash。
 */
#include "bl_flash.h"

#include "bl_partition.h"
#include "gd32f4xx.h"
#include "gd32f4xx_fmc.h"

#include <string.h>

#define BL_FLASH_COPY_CHUNK_SIZE       256UL
#define BL_CRC32_INITIAL_VALUE         0xFFFFFFFFUL
#define BL_CRC32_POLYNOMIAL            0xEDB88320UL

static uint8_t s_flash_copy_buffer[BL_FLASH_COPY_CHUNK_SIZE];

static bool flash_range_is_valid(uint32_t address, uint32_t length)
{
    if ((length == 0UL) || (address < BL_FLASH_BASE_ADDR) ||
        (address > BL_FLASH_END_ADDR)) {
        return false;
    }
    /* 先用减法限制长度，避免address + length发生32位溢出。 */
    return length <= (BL_FLASH_END_ADDR - address + 1UL);
}

static void flash_clear_status_flags(void)
{
    fmc_flag_clear(FMC_FLAG_END);
    fmc_flag_clear(FMC_FLAG_RDDERR);
    fmc_flag_clear(FMC_FLAG_PGSERR);
    fmc_flag_clear(FMC_FLAG_PGMERR);
    fmc_flag_clear(FMC_FLAG_WPERR);
    fmc_flag_clear(FMC_FLAG_OPERR);
}

bool bl_flash_erase_range(uint32_t start_address, uint32_t length)
{
    uint32_t erase_length;
    uint32_t page_address;
    uint32_t primask;
    fmc_state_enum state;
    bool success = true;

    if (!flash_range_is_valid(start_address, length) ||
        ((start_address & (BL_FLASH_PAGE_SIZE - 1UL)) != 0UL)) {
        return false;
    }

    erase_length = (length + BL_FLASH_PAGE_SIZE - 1UL) &
                   ~(BL_FLASH_PAGE_SIZE - 1UL);
    if (!flash_range_is_valid(start_address, erase_length)) {
        return false;
    }

    primask = __get_PRIMASK();
    __disable_irq();
    fmc_unlock();
    flash_clear_status_flags();

    for (page_address = start_address;
         success && (page_address < (start_address + erase_length));
         page_address += BL_FLASH_PAGE_SIZE) {
        state = fmc_page_erase(page_address);
        if (state != FMC_READY) {
            success = false;
        }
    }

    fmc_lock();
    if (primask == 0UL) {
        __enable_irq();
    }
    return success;
}

bool bl_flash_program_and_verify(uint32_t address,
                                 const uint8_t *data,
                                 uint32_t length)
{
    uint32_t offset = 0UL;
    uint32_t word_value;
    uint32_t copy_length;
    uint32_t primask;
    fmc_state_enum state;
    bool success = true;

    if ((data == 0) || !flash_range_is_valid(address, length) ||
        ((address & 3UL) != 0UL)) {
        return false;
    }

    primask = __get_PRIMASK();
    __disable_irq();
    fmc_unlock();
    flash_clear_status_flags();

    while (success && (offset < length)) {
        word_value = 0xFFFFFFFFUL;
        copy_length = length - offset;
        if (copy_length > sizeof(word_value)) {
            copy_length = sizeof(word_value);
        }
        memcpy(&word_value, &data[offset], copy_length);
        state = fmc_word_program(address + offset, word_value);
        if (state != FMC_READY) {
            success = false;
        }
        offset += sizeof(word_value);
    }

    fmc_lock();
    if (primask == 0UL) {
        __enable_irq();
    }

    /* FMC返回成功后仍回读实际Flash内容，避免“调用成功但数据异常”。 */
    if (success &&
        (memcmp((const void *)(uintptr_t)address, data, length) != 0)) {
        success = false;
    }
    return success;
}

bool bl_flash_copy_and_verify(uint32_t destination,
                              uint32_t source,
                              uint32_t length)
{
    uint32_t copied = 0UL;
    uint32_t chunk_length;

    if (!flash_range_is_valid(destination, length) ||
        !flash_range_is_valid(source, length) ||
        ((destination & 3UL) != 0UL)) {
        return false;
    }

    while (copied < length) {
        chunk_length = length - copied;
        if (chunk_length > BL_FLASH_COPY_CHUNK_SIZE) {
            chunk_length = BL_FLASH_COPY_CHUNK_SIZE;
        }

        /* 先复制到RAM，再写目的Flash，隔离源区读取与目的区编程。 */
        memcpy(s_flash_copy_buffer,
               (const void *)(uintptr_t)(source + copied),
               chunk_length);
        if (!bl_flash_program_and_verify(destination + copied,
                                         s_flash_copy_buffer,
                                         chunk_length)) {
            return false;
        }
        copied += chunk_length;
    }

    return memcmp((const void *)(uintptr_t)destination,
                  (const void *)(uintptr_t)source,
                  length) == 0;
}

uint32_t bl_flash_crc32(uint32_t address, uint32_t length)
{
    const uint8_t *data = (const uint8_t *)(uintptr_t)address;
    uint32_t crc = BL_CRC32_INITIAL_VALUE;
    uint32_t index;
    uint32_t bit;

    if (!flash_range_is_valid(address, length)) {
        return 0UL;
    }

    for (index = 0UL; index < length; index++) {
        crc ^= data[index];
        for (bit = 0UL; bit < 8UL; bit++) {
            if ((crc & 1UL) != 0UL) {
                crc = (crc >> 1U) ^ BL_CRC32_POLYNOMIAL;
            } else {
                crc >>= 1U;
            }
        }
    }
    return crc ^ BL_CRC32_INITIAL_VALUE;
}

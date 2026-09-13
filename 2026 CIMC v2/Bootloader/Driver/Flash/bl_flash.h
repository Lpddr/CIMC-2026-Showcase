/*
 * 文件作用：声明Bootloader使用的片内Flash擦除、写入、复制和CRC32接口。
 */
#ifndef BOOTLOADER_DRIVER_FLASH_H
#define BOOTLOADER_DRIVER_FLASH_H

#include <stdbool.h>
#include <stdint.h>

bool bl_flash_erase_range(uint32_t start_address, uint32_t length);
bool bl_flash_program_and_verify(uint32_t address,
                                 const uint8_t *data,
                                 uint32_t length);
bool bl_flash_copy_and_verify(uint32_t destination,
                              uint32_t source,
                              uint32_t length);
uint32_t bl_flash_crc32(uint32_t address, uint32_t length);

#endif /* BOOTLOADER_DRIVER_FLASH_H */

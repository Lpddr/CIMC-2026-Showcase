#ifndef COMMON_BL_PARTITION_H
#define COMMON_BL_PARTITION_H

#include <stdint.h>

/* GD32F470VET6 internal Flash: 512 KiB, 0x08000000..0x0807FFFF. */
#define BL_FLASH_BASE_ADDR          0x08000000UL
#define BL_FLASH_TOTAL_SIZE         0x00080000UL
#define BL_FLASH_END_ADDR           (BL_FLASH_BASE_ADDR + BL_FLASH_TOTAL_SIZE - 1UL)
#define BL_FLASH_PAGE_SIZE          0x00001000UL

/* Bootloader image: 64 KiB. */
#define BL_BOOT_START_ADDR          0x08000000UL
#define BL_BOOT_SIZE                0x00010000UL
#define BL_BOOT_END_ADDR            (BL_BOOT_START_ADDR + BL_BOOT_SIZE - 1UL)

/* Shared Bootloader/APP parameter page: 4 KiB. */
#define BL_PARAM_START_ADDR         0x08010000UL
#define BL_PARAM_SIZE               0x00001000UL
#define BL_PARAM_END_ADDR           (BL_PARAM_START_ADDR + BL_PARAM_SIZE - 1UL)

/* Active APP image: 128 KiB. */
#define BL_APP1_START_ADDR          0x08011000UL
#define BL_APP1_SIZE                0x00020000UL
#define BL_APP1_END_ADDR            (BL_APP1_START_ADDR + BL_APP1_SIZE - 1UL)

/* Backup APP image: 128 KiB. */
#define BL_APP2_START_ADDR          0x08031000UL
#define BL_APP2_SIZE                0x00020000UL
#define BL_APP2_END_ADDR            (BL_APP2_START_ADDR + BL_APP2_SIZE - 1UL)

/* Incoming firmware staging area: 128 KiB. */
#define BL_TEMP_START_ADDR          0x08051000UL
#define BL_TEMP_SIZE                0x00020000UL
#define BL_TEMP_END_ADDR            (BL_TEMP_START_ADDR + BL_TEMP_SIZE - 1UL)

/* Compatibility aliases: persistent data means the shared parameter page. */
#define BL_DATA_START_ADDR          BL_PARAM_START_ADDR
#define BL_DATA_SIZE                BL_PARAM_SIZE
#define BL_DATA_END_ADDR            BL_PARAM_END_ADDR

/* Fail the build immediately if a later edit creates a gap or overlap. */
#if ((BL_BOOT_END_ADDR + 1UL) != BL_PARAM_START_ADDR)
#error "Bootloader and parameter partitions must be contiguous"
#endif

#if ((BL_PARAM_END_ADDR + 1UL) != BL_APP1_START_ADDR)
#error "Parameter and APP1 partitions must be contiguous"
#endif

#if ((BL_APP1_END_ADDR + 1UL) != BL_APP2_START_ADDR)
#error "APP1 and APP2 partitions must be contiguous"
#endif

#if ((BL_APP2_END_ADDR + 1UL) != BL_TEMP_START_ADDR)
#error "APP2 and TEMP partitions must be contiguous"
#endif

#if (BL_TEMP_END_ADDR > BL_FLASH_END_ADDR)
#error "Flash partitions exceed the physical Flash range"
#endif

#endif /* COMMON_BL_PARTITION_H */

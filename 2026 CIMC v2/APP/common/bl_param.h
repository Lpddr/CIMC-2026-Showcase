#ifndef COMMON_BL_PARAM_H
#define COMMON_BL_PARAM_H

#include <stdint.h>
#include "bl_partition.h"

/*
 * 文件作用：统一APP与Bootloader对4 KiB参数页的分区认识。
 * 擦除参数页前必须先备份整页，否则保存APP参数会误删Bootloader参数。
 */
#define BL_PARAM_SLOT_SIZE                  0x00000100UL
#define BL_PARAM_MAIN_ADDR                  (BL_PARAM_START_ADDR + 0x000UL)
#define BL_PARAM_BACKUP_ADDR                (BL_PARAM_START_ADDR + 0x100UL)
#define BL_UPGRADE_RECORD_ADDR              (BL_PARAM_START_ADDR + 0x200UL)
#define BL_UPGRADE_RECORD_SIZE              0x00000600UL
#define BL_APP_PARAM_ADDR                   (BL_PARAM_START_ADDR + 0x800UL)
#define BL_APP_PARAM_SIZE                   0x00000800UL

#define BL_PARAM_MAGIC                      0x5AA5C33CUL
#define BL_PARAM_TAIL_MAGIC                 0xA5A5C3C3UL
#define BL_PARAM_VERSION                    0x00010000UL

/* APP和Bootloader共享的升级状态。M09只冻结定义，M14以后才使用。 */
#define BL_UPDATE_FLAG_IDLE                 0x00000000UL
#define BL_UPDATE_FLAG_FAST_UPGRADE         0x55AA55AAUL
#define BL_UPDATE_FLAG_PENDING              0xAA55AA55UL
#define BL_UPDATE_FLAG_INSTALLING           0xA55AA55AUL
#define BL_UPDATE_FLAG_FAILED               0xDEAD0001UL

#define BL_ERR_NONE                         0UL
#define BL_ERR_PARAM_INVALID                1UL
#define BL_ERR_APP2_INVALID                 2UL
#define BL_ERR_COPY_FAILED                  3UL
#define BL_ERR_APP1_INVALID                 4UL
#define BL_ERR_FIRMWARE_TOO_LARGE           5UL
#define BL_ERR_FIRMWARE_MAGIC_INVALID       6UL
#define BL_ERR_FIRMWARE_CRC_INVALID         7UL

/*
 * Bootloader参数固定占256字节。CRC32只覆盖param_crc32之前的字段，
 * param_crc32与tail_magic本身不参加该CRC计算。
 */
typedef struct {
    uint32_t magic;
    uint32_t structure_version;
    uint32_t update_flag;
    uint32_t app1_addr;
    uint32_t app2_addr;
    uint32_t comm_device_id;
    uint32_t comm_baud_code;
    uint32_t app_size;
    uint32_t app_crc32;
    uint32_t update_counter;
    uint32_t last_error;
    uint32_t reserved[51];
    uint32_t param_crc32;
    uint32_t tail_magic;
} bl_param_t;

/* 编译期检查：结构或地址被改错时直接停止编译。 */
typedef char bl_param_size_must_be_256_bytes[
    (sizeof(bl_param_t) == BL_PARAM_SLOT_SIZE) ? 1 : -1
];

#if ((BL_PARAM_MAIN_ADDR + BL_PARAM_SLOT_SIZE) != BL_PARAM_BACKUP_ADDR)
#error "Boot parameter main and backup slots must be contiguous"
#endif

#if ((BL_APP_PARAM_ADDR + BL_APP_PARAM_SIZE) != (BL_PARAM_END_ADDR + 1UL))
#error "Parameter page layout must exactly fill the 4 KiB page"
#endif

#endif /* COMMON_BL_PARAM_H */

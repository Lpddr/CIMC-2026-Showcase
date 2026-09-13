/*
 * 文件作用：让Bootloader读取并更新与APP共享的4 KiB参数页。
 * 主、备参数使用同一结构和CRC范围；写入时保留升级记录与APP业务参数。
 */
#include "bl_param_store.h"

#include "gd32f4xx.h"
#include "gd32f4xx_fmc.h"

#include <stddef.h>
#include <string.h>

#define BL_CRC32_INITIAL_VALUE          0xFFFFFFFFUL
#define BL_CRC32_POLYNOMIAL             0xEDB88320UL
#define BL_FLASH_ERASED_WORD            0xFFFFFFFFUL
#define BL_DEVICE_ID_DEFAULT            0x0001UL
#define BL_DEVICE_ID_MAX                0xFFFEUL
#define BL_BAUD_CODE_DEFAULT            0x13UL

/* 整页镜像放在BSS，不占Bootloader仅1 KiB的函数调用栈。 */
static uint32_t s_bl_param_page_words[BL_PARAM_SIZE / sizeof(uint32_t)];

static uint32_t crc32_calculate(const uint8_t *data, uint32_t length)
{
    uint32_t crc = BL_CRC32_INITIAL_VALUE;
    uint32_t index;
    uint32_t bit;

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

static uint32_t param_calculate_crc(const bl_param_t *param)
{
    return crc32_calculate((const uint8_t *)param,
                           (uint32_t)offsetof(bl_param_t, param_crc32));
}

uint32_t bl_param_store_baudrate(uint32_t baud_code)
{
    switch (baud_code) {
    case 0x11UL:
        return 4800UL;
    case 0x12UL:
        return 9600UL;
    case 0x13UL:
        return 19200UL;
    case 0x14UL:
        return 115200UL;
    default:
        return 0UL;
    }
}

static bool update_flag_is_valid(uint32_t flag)
{
    return (flag == BL_UPDATE_FLAG_IDLE) ||
           (flag == BL_UPDATE_FLAG_FAST_UPGRADE) ||
           (flag == BL_UPDATE_FLAG_PENDING) ||
           (flag == BL_UPDATE_FLAG_INSTALLING) ||
           (flag == BL_UPDATE_FLAG_FAILED);
}

static bool param_is_valid(const bl_param_t *param)
{
    if ((param->magic != BL_PARAM_MAGIC) ||
        (param->tail_magic != BL_PARAM_TAIL_MAGIC) ||
        (param->structure_version != BL_PARAM_VERSION) ||
        (param->app1_addr != BL_APP1_START_ADDR) ||
        (param->app2_addr != BL_APP2_START_ADDR) ||
        !update_flag_is_valid(param->update_flag)) {
        return false;
    }

    if ((param->comm_device_id < BL_DEVICE_ID_DEFAULT) ||
        (param->comm_device_id > BL_DEVICE_ID_MAX) ||
        (bl_param_store_baudrate(param->comm_baud_code) == 0UL) ||
        (param->app_size > BL_APP1_SIZE) ||
        (param->app_size > BL_APP2_SIZE)) {
        return false;
    }
    return param->param_crc32 == param_calculate_crc(param);
}

void bl_param_store_set_defaults(bl_param_t *param)
{
    if (param == 0) {
        return;
    }

    memset(param, 0, sizeof(*param));
    param->magic = BL_PARAM_MAGIC;
    param->structure_version = BL_PARAM_VERSION;
    param->update_flag = BL_UPDATE_FLAG_IDLE;
    param->app1_addr = BL_APP1_START_ADDR;
    param->app2_addr = BL_APP2_START_ADDR;
    param->comm_device_id = BL_DEVICE_ID_DEFAULT;
    param->comm_baud_code = BL_BAUD_CODE_DEFAULT;
    param->last_error = BL_ERR_NONE;
    param->tail_magic = BL_PARAM_TAIL_MAGIC;
    param->param_crc32 = param_calculate_crc(param);
}

bool bl_param_store_load(bl_param_t *param)
{
    const bl_param_t *main_param =
        (const bl_param_t *)(uintptr_t)BL_PARAM_MAIN_ADDR;
    const bl_param_t *backup_param =
        (const bl_param_t *)(uintptr_t)BL_PARAM_BACKUP_ADDR;

    if (param == 0) {
        return false;
    }
    if (param_is_valid(main_param)) {
        memcpy(param, main_param, sizeof(*param));
        return true;
    }
    if (param_is_valid(backup_param)) {
        memcpy(param, backup_param, sizeof(*param));
        return true;
    }

    /* 两份都损坏时只返回安全默认值，由启动流程决定是否写回修复。 */
    bl_param_store_set_defaults(param);
    return false;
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

static bool flash_write_parameter_page(void)
{
    uint32_t primask;
    uint32_t index;
    fmc_state_enum state;
    bool success = true;

    primask = __get_PRIMASK();
    __disable_irq();
    fmc_unlock();
    flash_clear_status_flags();

    state = fmc_page_erase(BL_PARAM_START_ADDR);
    if (state != FMC_READY) {
        success = false;
    }

    for (index = 0UL;
         success && (index < (BL_PARAM_SIZE / sizeof(uint32_t)));
         index++) {
        if (s_bl_param_page_words[index] == BL_FLASH_ERASED_WORD) {
            continue;
        }
        state = fmc_word_program(BL_PARAM_START_ADDR +
                                 (index * sizeof(uint32_t)),
                                 s_bl_param_page_words[index]);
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

bool bl_param_store_save(bl_param_t *param)
{
    const void *flash_page = (const void *)(uintptr_t)BL_PARAM_START_ADDR;
    const bl_param_t *flash_main =
        (const bl_param_t *)(uintptr_t)BL_PARAM_MAIN_ADDR;
    const bl_param_t *flash_backup =
        (const bl_param_t *)(uintptr_t)BL_PARAM_BACKUP_ADDR;
    uint8_t *main_slot;
    uint8_t *backup_slot;
    bool success;

    if (param == 0) {
        return false;
    }

    /* 固定字段由保存接口统一收口，防止调用者遗漏地址或Magic。 */
    param->magic = BL_PARAM_MAGIC;
    param->structure_version = BL_PARAM_VERSION;
    param->app1_addr = BL_APP1_START_ADDR;
    param->app2_addr = BL_APP2_START_ADDR;
    param->tail_magic = BL_PARAM_TAIL_MAGIC;
    param->param_crc32 = param_calculate_crc(param);
    if (!param_is_valid(param)) {
        return false;
    }

    memcpy(s_bl_param_page_words, flash_page, BL_PARAM_SIZE);
    main_slot = ((uint8_t *)s_bl_param_page_words) +
                (BL_PARAM_MAIN_ADDR - BL_PARAM_START_ADDR);
    backup_slot = ((uint8_t *)s_bl_param_page_words) +
                  (BL_PARAM_BACKUP_ADDR - BL_PARAM_START_ADDR);
    memset(main_slot, 0xFF, BL_PARAM_SLOT_SIZE);
    memset(backup_slot, 0xFF, BL_PARAM_SLOT_SIZE);
    memcpy(main_slot, param, sizeof(*param));
    memcpy(backup_slot, param, sizeof(*param));

    success = flash_write_parameter_page();
    if (success &&
        (memcmp(flash_page, s_bl_param_page_words, BL_PARAM_SIZE) != 0)) {
        success = false;
    }
    if (success &&
        (!param_is_valid(flash_main) || !param_is_valid(flash_backup))) {
        success = false;
    }
    return success;
}

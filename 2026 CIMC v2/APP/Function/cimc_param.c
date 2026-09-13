/*
 * M14补充：同一模块还负责安全更新共享页前部的Bootloader启动参数。
 * 文件作用：实现APP参数与M12告警记录的CRC32校验和片内Flash掉电保存。
 * 保存时采用“整页读到RAM -> 修改 -> 擦除 -> 整页写回 -> 回读校验”，
 * 从而保护同一4 KiB参数页内的Bootloader参数和升级记录。
 */
#include "cimc_param.h"

#include "bl_param.h"
#include "cimc_app.h"
#include "cimc_protocol_defs.h"
#include "dac.h"
#include "gd32f4xx.h"
#include "gd32f4xx_fmc.h"

#include <stddef.h>
#include <string.h>

#define CIMC_CRC32_INITIAL_VALUE             0xFFFFFFFFUL
#define CIMC_CRC32_POLYNOMIAL                0xEDB88320UL
#define CIMC_FLASH_ERASED_WORD               0xFFFFFFFFUL

/* 4 KiB整页镜像放在RAM中，按32位对齐后可直接逐字写回Flash。 */
static uint32_t s_param_page_words[BL_PARAM_SIZE / sizeof(uint32_t)];
static cimc_param_t s_param;
/* 参数结构接近700字节，回滚备份放BSS，避免占满启动文件配置的1 KiB栈。 */
static cimc_param_t s_param_backup;
static bool s_param_loaded;
static bool s_save_in_progress;

/* APP参数结构必须完整放入为它预留的2 KiB区域。 */
typedef char cimc_param_must_fit_app_slot[
    (sizeof(cimc_param_t) <= BL_APP_PARAM_SIZE) ? 1 : -1
];

static uint32_t crc32_calculate(const uint8_t *data, uint32_t length)
{
    uint32_t crc = CIMC_CRC32_INITIAL_VALUE;
    uint32_t i;
    uint32_t bit;

    /* 标准反射CRC32：异或输入字节，再逐位右移处理。 */
    for (i = 0UL; i < length; i++) {
        crc ^= data[i];
        for (bit = 0UL; bit < 8UL; bit++) {
            if ((crc & 1UL) != 0UL) {
                crc = (crc >> 1U) ^ CIMC_CRC32_POLYNOMIAL;
            } else {
                crc >>= 1U;
            }
        }
    }
    return crc ^ CIMC_CRC32_INITIAL_VALUE;
}

static uint32_t param_calculate_crc(const cimc_param_t *param)
{
    /* crc32字段之前的全部配置参加校验；CRC本身和尾魔术字不参加。 */
    return crc32_calculate((const uint8_t *)param,
                           (uint32_t)offsetof(cimc_param_t, crc32));
}

static uint32_t boot_param_calculate_crc(const bl_param_t *param)
{
    /* APP与Bootloader必须从同一字段起点计算到param_crc32之前。 */
    return crc32_calculate((const uint8_t *)param,
                           (uint32_t)offsetof(bl_param_t, param_crc32));
}

static bool boot_update_flag_is_valid(uint32_t flag)
{
    return (flag == BL_UPDATE_FLAG_IDLE) ||
           (flag == BL_UPDATE_FLAG_FAST_UPGRADE) ||
           (flag == BL_UPDATE_FLAG_PENDING) ||
           (flag == BL_UPDATE_FLAG_INSTALLING) ||
           (flag == BL_UPDATE_FLAG_FAILED);
}

static bool boot_param_fields_are_valid(const bl_param_t *param)
{
    if ((param->magic != BL_PARAM_MAGIC) ||
        (param->tail_magic != BL_PARAM_TAIL_MAGIC) ||
        (param->structure_version != BL_PARAM_VERSION) ||
        (param->app1_addr != BL_APP1_START_ADDR) ||
        (param->app2_addr != BL_APP2_START_ADDR) ||
        !boot_update_flag_is_valid(param->update_flag)) {
        return false;
    }

    if ((param->comm_device_id < CIMC_DEVICE_ID_MIN) ||
        (param->comm_device_id > CIMC_DEVICE_ID_MAX) ||
        (param->comm_baud_code > 0xFFUL) ||
        (cimc_baud_code_to_value((uint8_t)param->comm_baud_code) == 0UL) ||
        (param->app_size > BL_APP1_SIZE) ||
        (param->app_size > BL_APP2_SIZE)) {
        return false;
    }
    return true;
}

static bool boot_param_is_valid(const bl_param_t *param)
{
    return boot_param_fields_are_valid(param) &&
           (param->param_crc32 == boot_param_calculate_crc(param));
}

static void boot_param_set_defaults(bl_param_t *param)
{
    memset(param, 0, sizeof(*param));
    param->magic = BL_PARAM_MAGIC;
    param->structure_version = BL_PARAM_VERSION;
    param->update_flag = BL_UPDATE_FLAG_IDLE;
    param->app1_addr = BL_APP1_START_ADDR;
    param->app2_addr = BL_APP2_START_ADDR;
    param->comm_device_id = CIMC_DEVICE_ID_DEFAULT;
    param->comm_baud_code = CIMC_BAUD_CODE_DEFAULT;
    param->last_error = BL_ERR_NONE;
    param->tail_magic = BL_PARAM_TAIL_MAGIC;
    param->param_crc32 = boot_param_calculate_crc(param);
}

static bool float_is_finite(float value)
{
    uint32_t bits;

    /* IEEE-754指数全为1表示无穷大或NaN，不能作为业务参数。 */
    memcpy(&bits, &value, sizeof(bits));
    return (bits & 0x7F800000UL) != 0x7F800000UL;
}

uint32_t cimc_baud_code_to_value(uint8_t code)
{
    switch (code) {
    case CIMC_BAUD_CODE_4800:
        return 4800UL;
    case CIMC_BAUD_CODE_9600:
        return 9600UL;
    case CIMC_BAUD_CODE_19200:
        return 19200UL;
    case CIMC_BAUD_CODE_115200:
        return 115200UL;
    default:
        return 0UL;
    }
}

static bool param_fields_are_valid(const cimc_param_t *param)
{
    uint8_t index;

    if ((param->magic != CIMC_APP_PARAM_MAGIC) ||
        (param->tail_magic != CIMC_APP_PARAM_TAIL_MAGIC) ||
        (param->structure_version != CIMC_APP_PARAM_VERSION) ||
        (param->structure_size != (uint16_t)sizeof(cimc_param_t))) {
        return false;
    }

    if ((param->device_id < CIMC_DEVICE_ID_MIN) ||
        (param->device_id > CIMC_DEVICE_ID_MAX) ||
        (cimc_baud_code_to_value(param->baud_code) == 0UL)) {
        return false;
    }

    if (((param->alarm_mode != CIMC_ALARM_MODE_ACTIVE) &&
         (param->alarm_mode != CIMC_ALARM_MODE_PASSIVE)) ||
        ((param->report_interval_code != CIMC_REPORT_INTERVAL_CODE_1S) &&
         (param->report_interval_code != CIMC_REPORT_INTERVAL_CODE_3S) &&
         (param->report_interval_code != CIMC_REPORT_INTERVAL_CODE_5S))) {
        return false;
    }

    if (param->alarm_count > CIMC_ALARM_RECORD_COUNT) {
        return false;
    }
    for (index = 0U; index < (uint8_t)param->alarm_count; index++) {
        /* 每条记录必须在固定64字节区域内找到字符串结束符。 */
        if (memchr(param->alarm_log[index], '\0',
                   CIMC_ALARM_RECORD_TEXT_SIZE) == 0) {
            return false;
        }
    }

    /* 变比必须为有限正数；阈值允许正负，但不能是NaN或无穷大。 */
    if (!float_is_finite(param->ratio_ch0) || (param->ratio_ch0 <= 0.0f) ||
        !float_is_finite(param->ratio_ch1) || (param->ratio_ch1 <= 0.0f) ||
        !float_is_finite(param->threshold_ch0) ||
        !float_is_finite(param->threshold_ch1) ||
        !float_is_finite(param->threshold_ch2) ||
        (param->dac_raw > BSP_DAC_MAX_RAW_VALUE)) {
        return false;
    }

    return true;
}

static bool param_is_valid(const cimc_param_t *param)
{
    if (!param_fields_are_valid(param)) {
        return false;
    }
    return param->crc32 == param_calculate_crc(param);
}

static void param_set_defaults(void)
{
    memset(&s_param, 0, sizeof(s_param));

    s_param.magic = CIMC_APP_PARAM_MAGIC;
    s_param.structure_version = CIMC_APP_PARAM_VERSION;
    s_param.structure_size = (uint16_t)sizeof(cimc_param_t);
    s_param.device_id = CIMC_DEVICE_ID_DEFAULT;
    s_param.baud_code = CIMC_BAUD_CODE_DEFAULT;
    s_param.alarm_mode = CIMC_ALARM_MODE_PASSIVE;
    s_param.report_interval_code = CIMC_REPORT_INTERVAL_CODE_1S;
    s_param.ratio_ch0 = CIMC_RATIO_CH0_DEFAULT;
    s_param.ratio_ch1 = CIMC_RATIO_CH1_DEFAULT;
    s_param.threshold_ch0 = CIMC_THRESHOLD_CH0_DEFAULT;
    s_param.threshold_ch1 = CIMC_THRESHOLD_CH1_DEFAULT;
    s_param.threshold_ch2 = CIMC_THRESHOLD_CH2_DEFAULT;
    s_param.dac_raw = CIMC_DAC_RAW_DEFAULT;
    s_param.crc32 = param_calculate_crc(&s_param);
    s_param.tail_magic = CIMC_APP_PARAM_TAIL_MAGIC;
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

    /* 保存窗口内禁止Flash取指中断插入，并保留调用前的中断开关状态。 */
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
        /* 擦除后本来就是全1，跳过0xFFFFFFFF可减少无意义编程操作。 */
        if (s_param_page_words[index] == CIMC_FLASH_ERASED_WORD) {
            continue;
        }
        state = fmc_word_program(BL_PARAM_START_ADDR +
                                 (index * sizeof(uint32_t)),
                                 s_param_page_words[index]);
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

bool cimc_param_save(void)
{
    uint8_t *app_slot;
    const void *flash_page = (const void *)(uintptr_t)BL_PARAM_START_ADDR;
    const cimc_param_t *flash_param =
        (const cimc_param_t *)(uintptr_t)BL_APP_PARAM_ADDR;
    bool success;

    if (!s_param_loaded || s_save_in_progress ||
        !param_fields_are_valid(&s_param)) {
        return false;
    }

    s_save_in_progress = true;
    s_param.crc32 = param_calculate_crc(&s_param);

    /* 先复制完整4 KiB，保留前半页Bootloader参数和升级记录。 */
    memcpy(s_param_page_words, flash_page, BL_PARAM_SIZE);
    app_slot = ((uint8_t *)s_param_page_words) +
               (BL_APP_PARAM_ADDR - BL_PARAM_START_ADDR);
    memset(app_slot, 0xFF, BL_APP_PARAM_SIZE);
    memcpy(app_slot, &s_param, sizeof(s_param));

    success = flash_write_parameter_page();

    /* 不能只相信FMC返回值：整页字节和参数CRC都必须回读正确。 */
    if (success &&
        (memcmp(flash_page, s_param_page_words, BL_PARAM_SIZE) != 0)) {
        success = false;
    }
    if (success && !param_is_valid(flash_param)) {
        success = false;
    }

    s_save_in_progress = false;
    return success;
}

bool cimc_param_load(void)
{
    const cimc_param_t *flash_param =
        (const cimc_param_t *)(uintptr_t)BL_APP_PARAM_ADDR;

    if (param_is_valid(flash_param)) {
        memcpy(&s_param, flash_param, sizeof(s_param));
        s_param_loaded = true;
        return true;
    }

    /* 首次上电或CRC损坏：使用安全默认值，并立即建立有效Flash记录。 */
    param_set_defaults();
    s_param_loaded = true;
    return cimc_param_save();
}

bool cimc_app_init(void)
{
    return cimc_param_load();
}

bool cimc_param_factory_reset(void)
{
    param_set_defaults();
    s_param_loaded = true;
    return cimc_param_save();
}

uint16_t cimc_get_device_id(void)
{
    return s_param.device_id;
}

bool cimc_set_device_id(uint16_t id)
{
    uint16_t old_id;
    uint32_t old_crc;

    if (!s_param_loaded || (id < CIMC_DEVICE_ID_MIN) ||
        (id > CIMC_DEVICE_ID_MAX)) {
        return false;
    }
    if (id == s_param.device_id) {
        return true;
    }

    old_id = s_param.device_id;
    old_crc = s_param.crc32;
    s_param.device_id = id;
    if (!cimc_param_save()) {
        s_param.device_id = old_id;
        s_param.crc32 = old_crc;
        return false;
    }
    return true;
}

uint8_t cimc_get_baud_code(void)
{
    return s_param.baud_code;
}

bool cimc_set_baud_code(uint8_t code)
{
    uint8_t old_code;
    uint32_t old_crc;

    if (!s_param_loaded || (cimc_baud_code_to_value(code) == 0UL)) {
        return false;
    }
    if (code == s_param.baud_code) {
        return true;
    }

    old_code = s_param.baud_code;
    old_crc = s_param.crc32;
    s_param.baud_code = code;
    if (!cimc_param_save()) {
        s_param.baud_code = old_code;
        s_param.crc32 = old_crc;
        return false;
    }
    return true;
}

bool cimc_set_ratio(uint8_t channel, float value)
{
    float *target;
    float old_value;
    uint32_t old_crc;

    if (!s_param_loaded || !float_is_finite(value) || (value <= 0.0f)) {
        return false;
    }
    if (channel == CIMC_CHANNEL_CH0) {
        target = &s_param.ratio_ch0;
    } else if (channel == CIMC_CHANNEL_CH1) {
        target = &s_param.ratio_ch1;
    } else {
        return false;
    }
    if (value == *target) {
        return true;
    }

    old_value = *target;
    old_crc = s_param.crc32;
    *target = value;
    if (!cimc_param_save()) {
        *target = old_value;
        s_param.crc32 = old_crc;
        return false;
    }
    return true;
}

float cimc_get_ratio(uint8_t channel)
{
    if (channel == CIMC_CHANNEL_CH0) {
        return s_param.ratio_ch0;
    }
    if (channel == CIMC_CHANNEL_CH1) {
        return s_param.ratio_ch1;
    }
    return 0.0f;
}

bool cimc_set_threshold(uint8_t channel, float value)
{
    float *target;
    float old_value;
    uint32_t old_crc;

    if (!s_param_loaded || !float_is_finite(value)) {
        return false;
    }
    if (channel == CIMC_CHANNEL_CH0) {
        target = &s_param.threshold_ch0;
    } else if (channel == CIMC_CHANNEL_CH1) {
        target = &s_param.threshold_ch1;
    } else if (channel == CIMC_CHANNEL_CH2) {
        target = &s_param.threshold_ch2;
    } else {
        return false;
    }
    if (value == *target) {
        return true;
    }

    old_value = *target;
    old_crc = s_param.crc32;
    *target = value;
    if (!cimc_param_save()) {
        *target = old_value;
        s_param.crc32 = old_crc;
        return false;
    }
    return true;
}

float cimc_get_threshold(uint8_t channel)
{
    if (channel == CIMC_CHANNEL_CH0) {
        return s_param.threshold_ch0;
    }
    if (channel == CIMC_CHANNEL_CH1) {
        return s_param.threshold_ch1;
    }
    if (channel == CIMC_CHANNEL_CH2) {
        return s_param.threshold_ch2;
    }
    return 0.0f;
}

bool cimc_set_report_interval_code(uint8_t code)
{
    uint8_t old_code;
    uint32_t old_crc;

    if (!s_param_loaded ||
        ((code != CIMC_REPORT_INTERVAL_CODE_1S) &&
         (code != CIMC_REPORT_INTERVAL_CODE_3S) &&
         (code != CIMC_REPORT_INTERVAL_CODE_5S))) {
        return false;
    }
    if (code == s_param.report_interval_code) {
        return true;
    }

    old_code = s_param.report_interval_code;
    old_crc = s_param.crc32;
    s_param.report_interval_code = code;
    if (!cimc_param_save()) {
        /* Flash保存失败时恢复RAM旧值，避免“看似已设置、重启又丢失”。 */
        s_param.report_interval_code = old_code;
        s_param.crc32 = old_crc;
        return false;
    }
    return true;
}

uint32_t cimc_get_report_interval_ms(void)
{
    switch (s_param.report_interval_code) {
    case CIMC_REPORT_INTERVAL_CODE_3S:
        return 3000UL;
    case CIMC_REPORT_INTERVAL_CODE_5S:
        return 5000UL;
    case CIMC_REPORT_INTERVAL_CODE_1S:
    default:
        return 1000UL;
    }
}

uint16_t cimc_param_get_dac_raw(void)
{
    return s_param.dac_raw;
}

bool cimc_param_store_dac_raw(uint16_t raw)
{
    uint16_t old_raw;
    uint32_t old_crc;

    if (!s_param_loaded || (raw > BSP_DAC_MAX_RAW_VALUE)) {
        return false;
    }
    if (raw == s_param.dac_raw) {
        return true;
    }

    old_raw = s_param.dac_raw;
    old_crc = s_param.crc32;
    s_param.dac_raw = raw;
    if (!cimc_param_save()) {
        s_param.dac_raw = old_raw;
        s_param.crc32 = old_crc;
        return false;
    }
    return true;
}

bool cimc_param_set_alarm_mode(uint8_t mode)
{
    uint8_t old_mode;
    uint32_t old_crc;

    if (!s_param_loaded ||
        ((mode != CIMC_ALARM_MODE_ACTIVE) &&
         (mode != CIMC_ALARM_MODE_PASSIVE))) {
        return false;
    }
    if (mode == s_param.alarm_mode) {
        return true;
    }

    old_mode = s_param.alarm_mode;
    old_crc = s_param.crc32;
    s_param.alarm_mode = mode;
    if (!cimc_param_save()) {
        s_param.alarm_mode = old_mode;
        s_param.crc32 = old_crc;
        return false;
    }
    return true;
}

uint8_t cimc_param_get_alarm_mode(void)
{
    return s_param.alarm_mode;
}

uint8_t cimc_param_get_alarm_record_count(void)
{
    return (uint8_t)s_param.alarm_count;
}

const char *cimc_param_get_alarm_record(uint8_t index)
{
    if (!s_param_loaded || (index >= (uint8_t)s_param.alarm_count)) {
        return 0;
    }
    return s_param.alarm_log[index];
}

bool cimc_param_push_alarm_record(const char *record)
{
    uint8_t index;
    uint32_t length;

    if (!s_param_loaded || (record == 0)) {
        return false;
    }
    length = (uint32_t)strlen(record);
    if (length >= CIMC_ALARM_RECORD_TEXT_SIZE) {
        return false;
    }

    /* 先备份RAM参数；Flash保存失败时能够完整回滚。 */
    memcpy(&s_param_backup, &s_param, sizeof(s_param_backup));
    for (index = CIMC_ALARM_RECORD_COUNT - 1U; index > 0U; index--) {
        memcpy(s_param.alarm_log[index],
               s_param.alarm_log[index - 1U],
               CIMC_ALARM_RECORD_TEXT_SIZE);
    }
    memset(s_param.alarm_log[0], 0, CIMC_ALARM_RECORD_TEXT_SIZE);
    memcpy(s_param.alarm_log[0], record, length);
    if (s_param.alarm_count < CIMC_ALARM_RECORD_COUNT) {
        s_param.alarm_count++;
    }

    if (!cimc_param_save()) {
        memcpy(&s_param, &s_param_backup, sizeof(s_param));
        return false;
    }
    return true;
}

bool cimc_param_clear_alarm_records(void)
{
    if (!s_param_loaded) {
        return false;
    }

    memcpy(&s_param_backup, &s_param, sizeof(s_param_backup));
    memset(s_param.alarm_log, 0, sizeof(s_param.alarm_log));
    s_param.alarm_count = 0UL;
    if (!cimc_param_save()) {
        memcpy(&s_param, &s_param_backup, sizeof(s_param));
        return false;
    }
    return true;
}

bool cimc_request_bootloader(void)
{
    const bl_param_t *flash_main =
        (const bl_param_t *)(uintptr_t)BL_PARAM_MAIN_ADDR;
    const bl_param_t *flash_backup =
        (const bl_param_t *)(uintptr_t)BL_PARAM_BACKUP_ADDR;
    const void *flash_page = (const void *)(uintptr_t)BL_PARAM_START_ADDR;
    uint8_t *main_slot;
    uint8_t *backup_slot;
    bl_param_t boot_param;
    bool success;

    if (!s_param_loaded || s_save_in_progress) {
        return false;
    }

    /* 主记录损坏时尝试备份；两份都无效才建立安全默认记录。 */
    if (boot_param_is_valid(flash_main)) {
        memcpy(&boot_param, flash_main, sizeof(boot_param));
    } else if (boot_param_is_valid(flash_backup)) {
        memcpy(&boot_param, flash_backup, sizeof(boot_param));
    } else {
        boot_param_set_defaults(&boot_param);
    }

    /* 0501只改变启动意图，并同步Bootloader继续通信所需的ID和波特率。 */
    boot_param.update_flag = BL_UPDATE_FLAG_FAST_UPGRADE;
    boot_param.comm_device_id = s_param.device_id;
    boot_param.comm_baud_code = s_param.baud_code;
    boot_param.last_error = BL_ERR_NONE;
    boot_param.param_crc32 = boot_param_calculate_crc(&boot_param);

    s_save_in_progress = true;
    memcpy(s_param_page_words, flash_page, BL_PARAM_SIZE);
    main_slot = ((uint8_t *)s_param_page_words) +
                (BL_PARAM_MAIN_ADDR - BL_PARAM_START_ADDR);
    backup_slot = ((uint8_t *)s_param_page_words) +
                  (BL_PARAM_BACKUP_ADDR - BL_PARAM_START_ADDR);

    /* 同一次整页写回中更新主、备两份，其他升级记录和APP参数保持不变。 */
    memset(main_slot, 0xFF, BL_PARAM_SLOT_SIZE);
    memset(backup_slot, 0xFF, BL_PARAM_SLOT_SIZE);
    memcpy(main_slot, &boot_param, sizeof(boot_param));
    memcpy(backup_slot, &boot_param, sizeof(boot_param));

    success = flash_write_parameter_page();
    if (success &&
        (memcmp(flash_page, s_param_page_words, BL_PARAM_SIZE) != 0)) {
        success = false;
    }
    if (success &&
        (!boot_param_is_valid(flash_main) ||
         !boot_param_is_valid(flash_backup))) {
        success = false;
    }

    s_save_in_progress = false;
    return success;
}

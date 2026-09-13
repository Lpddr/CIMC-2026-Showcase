#ifndef CIMC_APP_H
#define CIMC_APP_H

#include <stdbool.h>
#include <stdint.h>

/* Product identity frozen in M00. */
#define CIMC_TEAM_ID_DEFAULT                 "0001"
#define CIMC_DEVICE_ID_DEFAULT               0x0001U
#define CIMC_VERSION_MAJOR                   2U
#define CIMC_VERSION_MINOR                   0U
#define CIMC_VERSION_PATCH                   1U
#define CIMC_VERSION_BUILD                   0U

/* Safe factory values: power-on must not immediately generate an alarm. */
#define CIMC_RATIO_CH0_DEFAULT               1.0f
#define CIMC_RATIO_CH1_DEFAULT               1.0f
#define CIMC_THRESHOLD_CH0_DEFAULT           100.0f
#define CIMC_THRESHOLD_CH1_DEFAULT           100.0f
#define CIMC_THRESHOLD_CH2_DEFAULT           100.0f
#define CIMC_DAC_RAW_DEFAULT                 0U

#define CIMC_CHANNEL_CH0                     0U
#define CIMC_CHANNEL_CH1                     1U
#define CIMC_CHANNEL_CH2                     2U

/* M09持久化参数格式：保存在共享参数页的APP专用区域。 */
#define CIMC_APP_PARAM_MAGIC                 0x43494D43UL /* ASCII "CIMC" */
#define CIMC_APP_PARAM_TAIL_MAGIC            0xA5C35A3CUL
#define CIMC_APP_PARAM_VERSION               0x00010000UL
#define CIMC_ALARM_RECORD_COUNT              10U
#define CIMC_ALARM_RECORD_TEXT_SIZE          64U

typedef struct {
    uint32_t magic;
    uint32_t structure_version;
    uint16_t structure_size;
    uint16_t device_id;
    uint8_t baud_code;
    uint8_t alarm_mode;
    uint8_t report_interval_code;
    uint8_t reserved0;
    float ratio_ch0;
    float ratio_ch1;
    float threshold_ch0;
    float threshold_ch1;
    float threshold_ch2;
    uint16_t dac_raw;
    uint16_t reserved1;
    uint32_t alarm_count;
    char alarm_log[CIMC_ALARM_RECORD_COUNT][CIMC_ALARM_RECORD_TEXT_SIZE];
    uint32_t crc32;
    uint32_t tail_magic;
} cimc_param_t;

/* 参数保存入口：启动加载、显式保存以及恢复出厂默认值。 */
bool cimc_app_init(void);
bool cimc_param_load(void);
bool cimc_param_save(void);
bool cimc_param_factory_reset(void);

uint16_t cimc_get_device_id(void);
bool cimc_set_device_id(uint16_t id);
uint8_t cimc_get_baud_code(void);
uint32_t cimc_baud_code_to_value(uint8_t code);
bool cimc_set_baud_code(uint8_t code);

float cimc_get_ch0_value(void);
float cimc_get_ch1_value(void);
float cimc_get_ch2_value(void);
bool cimc_set_ratio(uint8_t channel, float value);
float cimc_get_ratio(uint8_t channel);
bool cimc_set_threshold(uint8_t channel, float value);
float cimc_get_threshold(uint8_t channel);
bool cimc_set_dac_raw(uint16_t raw);

bool cimc_set_utc(uint32_t utc);
uint32_t cimc_get_utc(void);
bool cimc_utc_to_string(uint32_t utc, char *out, uint16_t out_size);

bool cimc_set_report_interval_code(uint8_t code);
uint32_t cimc_get_report_interval_ms(void);
/* M11运行状态接口：命令层切换状态，runtime任务负责定时发送。 */
void cimc_auto_report_start(void);
void cimc_auto_report_stop(void);
bool cimc_auto_report_is_active(void);

bool cimc_alarm_set_mode(uint8_t mode);
uint8_t cimc_alarm_get_mode(void);
void cimc_alarm_check(void);
bool cimc_alarm_clear(void);
uint16_t cimc_alarm_format_recent(char *out, uint16_t out_size);

bool cimc_request_bootloader(void);

#endif /* CIMC_APP_H */

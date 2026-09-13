/*
 * 文件作用：实现M12阈值越限边沿检测、最近10条记录和主动上报。
 * 只有“未超限 -> 超限”时写一次Flash，持续超限不会重复擦写。
 */
#include "cimc_alarm.h"

#include "cimc_app.h"
#include "cimc_param.h"
#include "cimc_protocol_defs.h"
#include "cimc_protocol_service.h"
#include "pt100.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define CIMC_ALARM_PENDING_COUNT             3U
#define CIMC_ALARM_EMPTY_TEXT                 "empty\r\n"
#define CIMC_ALARM_NUMBER_LIMIT               999999.0f

typedef struct {
    char *data;
    uint16_t size;
    uint16_t used;
} text_writer_t;

static bool s_previous_over[CIMC_CHANNEL_CH2 + 1U];
static char s_pending_text[CIMC_ALARM_PENDING_COUNT]
                          [CIMC_ALARM_RECORD_TEXT_SIZE];
static uint8_t s_pending_count;

static bool writer_put_char(text_writer_t *writer, char value)
{
    if ((writer == 0) || ((uint32_t)writer->used + 1UL >= writer->size)) {
        return false;
    }
    writer->data[writer->used++] = value;
    writer->data[writer->used] = '\0';
    return true;
}

static bool writer_put_text(text_writer_t *writer, const char *text)
{
    while ((text != 0) && (*text != '\0')) {
        if (!writer_put_char(writer, *text++)) {
            return false;
        }
    }
    return text != 0;
}

static bool writer_put_uint(text_writer_t *writer, uint32_t value)
{
    char reverse_digits[10];
    uint8_t count = 0U;

    do {
        reverse_digits[count++] = (char)('0' + (value % 10UL));
        value /= 10UL;
    } while ((value != 0UL) && (count < sizeof(reverse_digits)));

    while (count > 0U) {
        if (!writer_put_char(writer, reverse_digits[--count])) {
            return false;
        }
    }
    return true;
}

static bool writer_put_fixed_2(text_writer_t *writer, float value)
{
    uint32_t scaled;
    uint32_t fraction;

    /* 限制文本宽度，避免异常参数导致64字节记录溢出。 */
    if (value > CIMC_ALARM_NUMBER_LIMIT) {
        return writer_put_text(writer, "large");
    }
    if (value < -CIMC_ALARM_NUMBER_LIMIT) {
        return writer_put_text(writer, "-large");
    }
    if (value < 0.0f) {
        if (!writer_put_char(writer, '-')) {
            return false;
        }
        value = -value;
    }

    scaled = (uint32_t)(value * 100.0f + 0.5f);
    fraction = scaled % 100UL;
    return writer_put_uint(writer, scaled / 100UL) &&
           writer_put_char(writer, '.') &&
           writer_put_char(writer, (char)('0' + (fraction / 10UL))) &&
           writer_put_char(writer, (char)('0' + (fraction % 10UL)));
}

static bool alarm_format_line(uint8_t channel,
                              float threshold,
                              float actual,
                              char *out,
                              uint16_t out_size)
{
    char time_text[20];
    text_writer_t writer;

    if ((out == 0) || (out_size == 0U) ||
        !cimc_utc_to_string(cimc_get_utc(), time_text, sizeof(time_text))) {
        return false;
    }
    writer.data = out;
    writer.size = out_size;
    writer.used = 0U;
    out[0] = '\0';

    return writer_put_text(&writer, time_text) &&
           writer_put_text(&writer, " | CH") &&
           writer_put_char(&writer, (char)('0' + channel)) &&
           writer_put_text(&writer, " | ") &&
           writer_put_fixed_2(&writer, threshold) &&
           writer_put_text(&writer, " | ") &&
           writer_put_fixed_2(&writer, actual) &&
           writer_put_text(&writer, "\r\n");
}

static bool alarm_value_is_over(uint8_t channel, float actual)
{
    /* CH2的999.99是PT100开路故障标记，不当作普通温度阈值事件。 */
    if ((channel == CIMC_CHANNEL_CH2) &&
        (actual >= PT100_FAULT_TEMPERATURE_C)) {
        return false;
    }
    return actual > cimc_get_threshold(channel);
}

static void pending_push(const char *text)
{
    uint32_t length;

    if ((text == 0) || (s_pending_count >= CIMC_ALARM_PENDING_COUNT)) {
        return;
    }
    length = (uint32_t)strlen(text);
    if (length >= CIMC_ALARM_RECORD_TEXT_SIZE) {
        return;
    }
    memcpy(s_pending_text[s_pending_count], text, length + 1UL);
    s_pending_count++;
}

static void pending_flush(void)
{
    uint8_t index;

    /* 上位机正在发送命令时先不抢占RS485半双工总线。 */
    if ((s_pending_count == 0U) || cimc_protocol_rx_busy()) {
        return;
    }
    for (index = 0U; index < s_pending_count; index++) {
        cimc_protocol_service_send_text(s_pending_text[index],
                                        (uint16_t)strlen(s_pending_text[index]));
    }
    s_pending_count = 0U;
}

static void alarm_check_channel(uint8_t channel, float actual)
{
    bool current_over = alarm_value_is_over(channel, actual);
    char record[CIMC_ALARM_RECORD_TEXT_SIZE];

    if (current_over && !s_previous_over[channel]) {
        if (alarm_format_line(channel,
                              cimc_get_threshold(channel),
                              actual,
                              record,
                              sizeof(record)) &&
            cimc_param_push_alarm_record(record)) {
            /* 先确保记录已保存，再根据模式决定是否主动输出。 */
            if (cimc_alarm_get_mode() == CIMC_ALARM_MODE_ACTIVE) {
                pending_push(record);
            }
            s_previous_over[channel] = true;
            return;
        }

        /* 保存失败则保留“未超限”状态，下次任务继续尝试，不假装成功。 */
        return;
    }
    s_previous_over[channel] = current_over;
}

void cimc_alarm_init(void)
{
    memset(s_previous_over, 0, sizeof(s_previous_over));
    memset(s_pending_text, 0, sizeof(s_pending_text));
    s_pending_count = 0U;
}

bool cimc_alarm_set_mode(uint8_t mode)
{
    return cimc_param_set_alarm_mode(mode);
}

uint8_t cimc_alarm_get_mode(void)
{
    return cimc_param_get_alarm_mode();
}

void cimc_alarm_check(void)
{
    pending_flush();
    alarm_check_channel(CIMC_CHANNEL_CH0, cimc_get_ch0_value());
    alarm_check_channel(CIMC_CHANNEL_CH1, cimc_get_ch1_value());
    alarm_check_channel(CIMC_CHANNEL_CH2, cimc_get_ch2_value());
    pending_flush();
}

bool cimc_alarm_clear(void)
{
    if (!cimc_param_clear_alarm_records()) {
        return false;
    }

    /* 清除时同步当前状态：若信号仍高，不会在下一轮立刻重建记录。 */
    s_previous_over[CIMC_CHANNEL_CH0] =
        alarm_value_is_over(CIMC_CHANNEL_CH0, cimc_get_ch0_value());
    s_previous_over[CIMC_CHANNEL_CH1] =
        alarm_value_is_over(CIMC_CHANNEL_CH1, cimc_get_ch1_value());
    s_previous_over[CIMC_CHANNEL_CH2] =
        alarm_value_is_over(CIMC_CHANNEL_CH2, cimc_get_ch2_value());
    s_pending_count = 0U;
    return true;
}

uint16_t cimc_alarm_format_recent(char *out, uint16_t out_size)
{
    uint8_t count = cimc_param_get_alarm_record_count();
    uint8_t index;
    uint16_t used = 0U;

    if ((out == 0) || (out_size == 0U)) {
        return 0U;
    }
    out[0] = '\0';

    /* 参数模块的0号记录最新，因此直接按0到count-1输出就是时间倒序。 */
    for (index = 0U; index < count; index++) {
        const char *record = cimc_param_get_alarm_record(index);
        uint16_t length;

        if (record == 0) {
            continue;
        }
        length = (uint16_t)strlen(record);
        if ((uint32_t)used + length + 1UL > out_size) {
            break;
        }
        memcpy(&out[used], record, length);
        used = (uint16_t)(used + length);
        out[used] = '\0';
    }

    if (used == 0U) {
        uint16_t empty_length = (uint16_t)(sizeof(CIMC_ALARM_EMPTY_TEXT) - 1U);

        if ((uint32_t)empty_length + 1UL <= out_size) {
            memcpy(out, CIMC_ALARM_EMPTY_TEXT, empty_length + 1U);
            used = empty_length;
        }
    }
    return used;
}

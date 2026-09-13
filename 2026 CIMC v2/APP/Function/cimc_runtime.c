/*
 * 文件作用：实现M11非阻塞调度、自动上报和OLED/LED，并调度M12告警。
 * 主循环只反复调用cimc_runtime_task，各任务到期才执行，不长时间阻塞。
 */
#include "cimc_runtime.h"

#include "cimc_alarm.h"
#include "cimc_app.h"
#include "cimc_protocol_defs.h"
#include "cimc_protocol_service.h"
#include "led.h"
#include "oled.h"
#include "systick.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define CIMC_PROTOCOL_TASK_PERIOD_MS         10UL
#define CIMC_SYSTEM_LED_PERIOD_MS            1000UL
#define CIMC_OLED_TASK_PERIOD_MS             200UL
#define CIMC_ALARM_TASK_PERIOD_MS            500UL

static bool s_auto_report_active;
static bool s_oled_dirty;
static uint32_t s_last_protocol_ms;
static uint32_t s_last_led_ms;
static uint32_t s_last_oled_ms;
static uint32_t s_last_alarm_ms;
static uint32_t s_next_report_ms;

static void payload_put_u32_be(uint8_t *payload, uint32_t value)
{
    payload[0] = (uint8_t)(value >> 24U);
    payload[1] = (uint8_t)(value >> 16U);
    payload[2] = (uint8_t)(value >> 8U);
    payload[3] = (uint8_t)value;
}

static void payload_put_float_be(uint8_t *payload, float value)
{
    uint32_t bits;

    /* 保留float的IEEE-754位模式，再按协议大端顺序放入payload。 */
    memcpy(&bits, &value, sizeof(bits));
    payload_put_u32_be(payload, bits);
}

static bool time_reached(uint32_t now, uint32_t deadline)
{
    /* 有符号差值写法可正确处理32位毫秒计数回绕。 */
    return (int32_t)(now - deadline) >= 0;
}

static void oled_show_runtime_state(void)
{
    /* 先用空格覆盖旧状态，避免AutoSample切回IDLE后残留字符。 */
    OLED_ShowString(0U, 0U,
                    (uint8_t *)("TEAM:" CIMC_TEAM_ID_DEFAULT),
                    8U, 1U);
    OLED_ShowString(0U, 8U, (uint8_t *)"            ", 8U, 1U);
    OLED_ShowString(0U, 8U,
                    s_auto_report_active ?
                    (uint8_t *)"AutoSample" : (uint8_t *)"IDLE",
                    8U, 1U);
    OLED_Refresh();
}

static void auto_report_send_once(void)
{
    uint8_t payload[12];

    /* 固定12字节：UTC(4B) + CH0 float(4B) + CH1 float(4B)。 */
    payload_put_u32_be(&payload[0], cimc_get_utc());
    payload_put_float_be(&payload[4], cimc_get_ch0_value());
    payload_put_float_be(&payload[8], cimc_get_ch1_value());
    cimc_protocol_service_send_frame(cimc_get_device_id(),
                                     CIMC_FRAME_TYPE_RESPONSE,
                                     CIMC_CMD_START_AUTO_REPORT,
                                     payload,
                                     sizeof(payload));
}

void cimc_auto_report_start(void)
{
    s_auto_report_active = true;
    s_next_report_ms = systick_get_ms();
    s_oled_dirty = true;
    led2_set(1U);
}

void cimc_auto_report_stop(void)
{
    s_auto_report_active = false;
    s_oled_dirty = true;
    led2_set(0U);
}

bool cimc_auto_report_is_active(void)
{
    return s_auto_report_active;
}

static void auto_report_task(uint32_t now)
{
    if (!s_auto_report_active || !time_reached(now, s_next_report_ms)) {
        return;
    }

    /* DMA已经收到命令时先让路，保证0303停止命令能及时被解析。 */
    if (cimc_protocol_rx_busy()) {
        return;
    }

    auto_report_send_once();
    /* 从本次发送时刻重新计时；主循环偶尔变慢也不会连续补发多帧。 */
    s_next_report_ms = now + cimc_get_report_interval_ms();
}

void cimc_runtime_init(void)
{
    uint32_t now = systick_get_ms();

    s_auto_report_active = false;
    s_oled_dirty = true;
    s_last_protocol_ms = now;
    s_last_led_ms = now;
    s_last_oled_ms = now;
    s_last_alarm_ms = now;
    s_next_report_ms = now;
    led2_set(0U);
    cimc_alarm_init();
    oled_show_runtime_state();
    s_oled_dirty = false;
}

void cimc_runtime_task(void)
{
    uint32_t now = systick_get_ms();

    /* 每个if都是一个很短的小任务；没有任务会占住主循环等待时间。 */
    if ((uint32_t)(now - s_last_protocol_ms) >=
        CIMC_PROTOCOL_TASK_PERIOD_MS) {
        s_last_protocol_ms = now;
        cimc_protocol_task(cimc_get_device_id());
    }

    if ((uint32_t)(now - s_last_led_ms) >=
        CIMC_SYSTEM_LED_PERIOD_MS) {
        s_last_led_ms = now;
        led1_toggle();
    }

    auto_report_task(now);

    if ((uint32_t)(now - s_last_alarm_ms) >=
        CIMC_ALARM_TASK_PERIOD_MS) {
        s_last_alarm_ms = now;
        cimc_alarm_check();
    }

    if (s_oled_dirty ||
        ((uint32_t)(now - s_last_oled_ms) >= CIMC_OLED_TASK_PERIOD_MS)) {
        s_last_oled_ms = now;
        oled_show_runtime_state();
        s_oled_dirty = false;
    }
}

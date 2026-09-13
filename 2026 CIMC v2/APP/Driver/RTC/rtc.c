/*
 * 文件作用：驱动GD32F470片内RTC，使用32.768kHz外部低速晶振计时。
 * 对外使用十进制日历，驱动内部负责和RTC寄存器要求的BCD格式互转。
 */
#include "rtc.h"

#define BSP_RTC_BACKUP_MAGIC       0x32F0U
#define BSP_RTC_ASYNC_PRESCALER    0x7FU
#define BSP_RTC_SYNC_PRESCALER     0x00FFU

/* 中断置位、主流程读取；volatile防止编译器缓存旧值。 */
static volatile bool s_wakeup_event;

static uint8_t decimal_to_bcd(uint8_t value)
{
    return (uint8_t)(((value / 10U) << 4U) | (value % 10U));
}

static uint8_t bcd_to_decimal(uint8_t value)
{
    return (uint8_t)(((value >> 4U) * 10U) + (value & 0x0FU));
}

static bool is_leap_year(uint16_t year)
{
    return (bool)(((year % 4U) == 0U) &&
                  (((year % 100U) != 0U) || ((year % 400U) == 0U)));
}

static uint8_t days_in_month(uint16_t year, uint8_t month)
{
    static const uint8_t days[12] = {
        31U, 28U, 31U, 30U, 31U, 30U,
        31U, 31U, 30U, 31U, 30U, 31U
    };
    uint8_t result;

    if ((month < 1U) || (month > 12U)) {
        return 0U;
    }

    result = days[month - 1U];
    if ((month == 2U) && is_leap_year(year)) {
        result = 29U;
    }
    return result;
}

static bool calendar_is_valid(const bsp_rtc_calendar_t *calendar)
{
    if (calendar == 0) {
        return false;
    }
    if ((calendar->year < 2000U) || (calendar->year > 2099U) ||
        (calendar->month < 1U) || (calendar->month > 12U) ||
        (calendar->day < 1U) ||
        (calendar->day > days_in_month(calendar->year, calendar->month)) ||
        (calendar->weekday < RTC_MONDAY) ||
        (calendar->weekday > RTC_SUNDAY) ||
        (calendar->hour > 23U) ||
        (calendar->minute > 59U) ||
        (calendar->second > 59U)) {
        return false;
    }
    return true;
}

bool bsp_rtc_set_calendar(const bsp_rtc_calendar_t *calendar)
{
    rtc_parameter_struct rtc_value;

    if (!calendar_is_valid(calendar)) {
        return false;
    }

    /* GD32 RTC日历寄存器使用BCD，例如十进制26写成0x26。 */
    rtc_value.year = decimal_to_bcd((uint8_t)(calendar->year - 2000U));
    rtc_value.month = decimal_to_bcd(calendar->month);
    rtc_value.date = decimal_to_bcd(calendar->day);
    rtc_value.day_of_week = calendar->weekday;
    rtc_value.hour = decimal_to_bcd(calendar->hour);
    rtc_value.minute = decimal_to_bcd(calendar->minute);
    rtc_value.second = decimal_to_bcd(calendar->second);
    rtc_value.factor_asyn = BSP_RTC_ASYNC_PRESCALER;
    rtc_value.factor_syn = BSP_RTC_SYNC_PRESCALER;
    rtc_value.am_pm = RTC_AM;
    rtc_value.display_format = RTC_24HOUR;

    rcu_periph_clock_enable(RCU_PMU);
    pmu_backup_write_enable();
    if (rtc_init(&rtc_value) == ERROR) {
        return false;
    }

    /* 备份寄存器标记RTC已经设置过，普通软件复位后不覆盖当前时间。 */
    RTC_BKP0 = BSP_RTC_BACKUP_MAGIC;
    return true;
}

bool bsp_rtc_get_calendar(bsp_rtc_calendar_t *calendar)
{
    rtc_parameter_struct rtc_value;

    if (calendar == 0) {
        return false;
    }

    rtc_current_time_get(&rtc_value);
    calendar->year = (uint16_t)(2000U + bcd_to_decimal(rtc_value.year));
    calendar->month = bcd_to_decimal(rtc_value.month);
    calendar->day = bcd_to_decimal(rtc_value.date);
    calendar->weekday = rtc_value.day_of_week;
    calendar->hour = bcd_to_decimal(rtc_value.hour);
    calendar->minute = bcd_to_decimal(rtc_value.minute);
    calendar->second = bcd_to_decimal(rtc_value.second);

    return calendar_is_valid(calendar);
}

bool bsp_rtc_init(const bsp_rtc_calendar_t *default_calendar)
{
    rcu_periph_clock_enable(RCU_PMU);
    pmu_backup_write_enable();

    /* LXTAL是板载32.768kHz低速晶振，专门给RTC提供稳定的秒时钟。 */
    rcu_osci_on(RCU_LXTAL);
    if (rcu_osci_stab_wait(RCU_LXTAL) == ERROR) {
        return false;
    }
    rcu_rtc_clock_config(RCU_RTCSRC_LXTAL);
    rcu_periph_clock_enable(RCU_RTC);

    if (rtc_register_sync_wait() == ERROR) {
        return false;
    }

    /* 第一次运行才写默认时间；已经设置过则继续使用RTC当前值。 */
    if (RTC_BKP0 != BSP_RTC_BACKUP_MAGIC) {
        return bsp_rtc_set_calendar(default_calendar);
    }
    return true;
}

bool bsp_rtc_prepare_wakeup(uint16_t seconds)
{
    if (seconds == 0U) {
        return false;
    }

    /* 先关闭旧计时并清标志，避免上一次唤醒事件让本次立即退出睡眠。 */
    rtc_interrupt_disable(RTC_INT_WAKEUP);
    if (rtc_wakeup_disable() == ERROR) {
        return false;
    }
    rtc_flag_clear(RTC_FLAG_WT);
    exti_interrupt_flag_clear(EXTI_22);
    s_wakeup_event = false;

    /* WAKEUP_CKSPRE为1Hz，因此装入seconds-1可在约seconds秒后触发。 */
    if (rtc_wakeup_clock_set(WAKEUP_CKSPRE) == ERROR) {
        return false;
    }
    if (rtc_wakeup_timer_set((uint16_t)(seconds - 1U)) == ERROR) {
        return false;
    }

    /* RTC唤醒信号经内部EXTI22进入NVIC，不需要占用外部GPIO。 */
    exti_init(EXTI_22, EXTI_INTERRUPT, EXTI_TRIG_RISING);
    nvic_irq_enable(RTC_WKUP_IRQn, 2U, 0U);
    rtc_interrupt_enable(RTC_INT_WAKEUP);
    rtc_wakeup_enable();
    return true;
}

void bsp_rtc_stop_wakeup(void)
{
    rtc_interrupt_disable(RTC_INT_WAKEUP);
    (void)rtc_wakeup_disable();
    rtc_flag_clear(RTC_FLAG_WT);
    exti_interrupt_flag_clear(EXTI_22);
    nvic_irq_disable(RTC_WKUP_IRQn);
}

bool bsp_rtc_wakeup_happened(void)
{
    return s_wakeup_event;
}

void bsp_rtc_wakeup_irq_handler(void)
{
    /* 中断只清标志并记录事件，耗时的外设恢复放回主流程执行。 */
    if (SET == rtc_flag_get(RTC_FLAG_WT)) {
        rtc_flag_clear(RTC_FLAG_WT);
        s_wakeup_event = true;
    }
    exti_interrupt_flag_clear(EXTI_22);
}

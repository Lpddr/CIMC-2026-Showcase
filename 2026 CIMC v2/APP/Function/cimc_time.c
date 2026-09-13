/*
 * 文件作用：实现UTC秒、RTC日历和时间字符串之间的转换。
 * 协议传UTC秒，RTC硬件存年月日时分秒；本文件连接这两种表示方式。
 */
#include "cimc_time.h"

#include "rtc.h"

#define CIMC_DEFAULT_UTC             1767225600UL /* 2026-01-01 00:00:00 UTC */
#define CIMC_SECONDS_PER_DAY         86400UL
#define CIMC_TIME_STRING_SIZE        20U

static bool s_time_ready;

static bool is_leap_year(uint16_t year)
{
    return (bool)(((year % 4U) == 0U) &&
                  (((year % 100U) != 0U) || ((year % 400U) == 0U)));
}

static uint16_t days_in_year(uint16_t year)
{
    return is_leap_year(year) ? 366U : 365U;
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

static bool utc_to_calendar(uint32_t utc, bsp_rtc_calendar_t *calendar)
{
    uint32_t days;
    uint32_t seconds_in_day;
    uint16_t year = 1970U;
    uint8_t month = 1U;

    if (calendar == 0) {
        return false;
    }

    days = utc / CIMC_SECONDS_PER_DAY;
    seconds_in_day = utc % CIMC_SECONDS_PER_DAY;

    while (days >= days_in_year(year)) {
        days -= days_in_year(year);
        year++;
    }
    while (days >= days_in_month(year, month)) {
        days -= days_in_month(year, month);
        month++;
    }

    /* GD32日历寄存器只保存00~99年，本工程明确映射为2000~2099。 */
    if ((year < 2000U) || (year > 2099U)) {
        return false;
    }

    calendar->year = year;
    calendar->month = month;
    calendar->day = (uint8_t)(days + 1U);
    calendar->hour = (uint8_t)(seconds_in_day / 3600UL);
    seconds_in_day %= 3600UL;
    calendar->minute = (uint8_t)(seconds_in_day / 60UL);
    calendar->second = (uint8_t)(seconds_in_day % 60UL);

    /* 1970-01-01是星期四；RTC使用星期一=1、星期日=7。 */
    calendar->weekday = (uint8_t)(((utc / CIMC_SECONDS_PER_DAY + 3UL) % 7UL) + 1UL);
    return true;
}

static bool calendar_to_utc(const bsp_rtc_calendar_t *calendar, uint32_t *utc)
{
    uint32_t days = 0UL;
    uint16_t year;
    uint8_t month;

    if ((calendar == 0) || (utc == 0) ||
        (calendar->year < 2000U) || (calendar->year > 2099U) ||
        (calendar->month < 1U) || (calendar->month > 12U) ||
        (calendar->day < 1U) ||
        (calendar->day > days_in_month(calendar->year, calendar->month)) ||
        (calendar->hour > 23U) || (calendar->minute > 59U) ||
        (calendar->second > 59U)) {
        return false;
    }

    for (year = 1970U; year < calendar->year; year++) {
        days += days_in_year(year);
    }
    for (month = 1U; month < calendar->month; month++) {
        days += days_in_month(calendar->year, month);
    }
    days += (uint32_t)(calendar->day - 1U);

    *utc = days * CIMC_SECONDS_PER_DAY +
           (uint32_t)calendar->hour * 3600UL +
           (uint32_t)calendar->minute * 60UL +
           calendar->second;
    return true;
}

bool cimc_time_init(void)
{
    bsp_rtc_calendar_t default_calendar;

    if (!utc_to_calendar(CIMC_DEFAULT_UTC, &default_calendar)) {
        return false;
    }
    s_time_ready = bsp_rtc_init(&default_calendar);
    return s_time_ready;
}

bool cimc_set_utc(uint32_t utc)
{
    bsp_rtc_calendar_t calendar;

    if (!s_time_ready && !cimc_time_init()) {
        return false;
    }
    if (!utc_to_calendar(utc, &calendar)) {
        return false;
    }
    return bsp_rtc_set_calendar(&calendar);
}

bool cimc_time_get_utc(uint32_t *utc)
{
    bsp_rtc_calendar_t calendar;

    if ((utc == 0) || (!s_time_ready && !cimc_time_init())) {
        return false;
    }
    if (!bsp_rtc_get_calendar(&calendar)) {
        return false;
    }
    return calendar_to_utc(&calendar, utc);
}

uint32_t cimc_get_utc(void)
{
    uint32_t utc = 0UL;

    (void)cimc_time_get_utc(&utc);
    return utc;
}

static void write_two_digits(char *out, uint8_t value)
{
    out[0] = (char)('0' + (value / 10U));
    out[1] = (char)('0' + (value % 10U));
}

bool cimc_utc_to_string(uint32_t utc, char *out, uint16_t out_size)
{
    bsp_rtc_calendar_t calendar;

    if ((out == 0) || (out_size < CIMC_TIME_STRING_SIZE) ||
        !utc_to_calendar(utc, &calendar)) {
        return false;
    }

    out[0] = (char)('0' + (calendar.year / 1000U));
    out[1] = (char)('0' + ((calendar.year / 100U) % 10U));
    out[2] = (char)('0' + ((calendar.year / 10U) % 10U));
    out[3] = (char)('0' + (calendar.year % 10U));
    out[4] = '-';
    write_two_digits(&out[5], calendar.month);
    out[7] = '-';
    write_two_digits(&out[8], calendar.day);
    out[10] = ' ';
    write_two_digits(&out[11], calendar.hour);
    out[13] = ':';
    write_two_digits(&out[14], calendar.minute);
    out[16] = ':';
    write_two_digits(&out[17], calendar.second);
    out[19] = '\0';
    return true;
}

bool cimc_time_prepare_wakeup(uint16_t seconds)
{
    if (!s_time_ready && !cimc_time_init()) {
        return false;
    }
    return bsp_rtc_prepare_wakeup(seconds);
}

void cimc_time_stop_wakeup(void)
{
    bsp_rtc_stop_wakeup();
}

bool cimc_time_wakeup_happened(void)
{
    return bsp_rtc_wakeup_happened();
}

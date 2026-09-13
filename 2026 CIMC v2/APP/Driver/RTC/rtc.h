/*
 * 文件作用：声明GD32F470片内RTC的最小硬件接口。
 * 本层只处理RTC时钟和日历寄存器，不解释CIMC命令或UTC协议字段。
 */
#ifndef BSP_RTC_H
#define BSP_RTC_H

#include "gd32f4xx.h"

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint16_t year;
    uint8_t month;
    uint8_t day;
    uint8_t weekday;
    uint8_t hour;
    uint8_t minute;
    uint8_t second;
} bsp_rtc_calendar_t;

bool bsp_rtc_init(const bsp_rtc_calendar_t *default_calendar);
bool bsp_rtc_set_calendar(const bsp_rtc_calendar_t *calendar);
bool bsp_rtc_get_calendar(bsp_rtc_calendar_t *calendar);

/* 配置RTC定时器和EXTI22/NVIC，作为深度睡眠的唤醒源。 */
bool bsp_rtc_prepare_wakeup(uint16_t seconds);
void bsp_rtc_stop_wakeup(void);
bool bsp_rtc_wakeup_happened(void);
void bsp_rtc_wakeup_irq_handler(void);

#endif /* BSP_RTC_H */

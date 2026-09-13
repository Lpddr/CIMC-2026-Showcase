#include "Function.h"
#include "cimc_app.h"
#include "cimc_protocol.h"
#include "cimc_runtime.h"
#include "led.h"
#include "oled.h"
#include "usart.h"

/* 文件作用：完成APP外设初始化，并进入M11非阻塞业务主循环。 */

void System_Init(void)
{
    systick_config();
    led1_init();

    OLED_Init();
    bsp_usart0_init();
    debug_usart_write("[APP] init ok\r\n");

    /* 先建立USART1-RS485硬件，再加载参数并启动协议DMA。 */
    bsp_usart1_init();
    cimc_protocol_init();

    /* 协议和采样准备好后，再启动OLED、LED和自动上报调度状态。 */
    cimc_runtime_init();
}

void UsrFunction(void)
{
    while (1) {
        /* 不在这里delay；各任务根据SysTick毫秒时间判断自己是否到期。 */
        cimc_runtime_task();
    }
}

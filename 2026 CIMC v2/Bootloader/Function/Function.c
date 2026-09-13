/*
 * 文件作用：组织Bootloader普通启动、0502固件接收和0503安装复位流程。
 * APP2校验失败或安装中断时不盲目跳APP1，避免执行可能已损坏的程序。
 */
#include "Function.h"
#include "bl_core.h"
#include "bl_param_store.h"
#include "bl_protocol.h"
#include "bl_upgrade.h"
#include "led.h"
#include "oled.h"
#include "usart.h"

#define BL_NORMAL_BOOT_WAIT_COUNT       20U
#define BL_NORMAL_BOOT_STEP_MS          250U
#define BL_UPGRADE_WAIT_MS              10000UL
#define BL_UPGRADE_POLL_MS              10UL

static void send_text(const char *text)
{
    uint16_t length = 0U;

    while (text[length] != '\0') {
        length++;
    }
    bl_usart1_send_data((const uint8_t *)text, length);
}

static void show_upgrade_countdown(uint32_t seconds)
{
    /* 题目只要求10、7、4、1秒四个提示，避免每秒刷屏占用RS485总线。 */
    switch (seconds) {
    case 10UL:
        send_text("wait for start Application(10s)......\r\n");
        break;
    case 7UL:
        send_text("wait for start Application(7s)......\r\n");
        break;
    case 4UL:
        send_text("wait for start Application(4s)......\r\n");
        break;
    case 1UL:
        send_text("wait for start Application(1s)......\r\n");
        break;
    default:
        break;
    }
}

static bool wait_prepare_command(uint16_t device_id)
{
    uint32_t elapsed_ms = 0UL;

    show_upgrade_countdown(10UL);
    while (elapsed_ms < BL_UPGRADE_WAIT_MS) {
        if (bl_protocol_poll_prepare(device_id)) {
            return true;
        }

        delay_1ms(BL_UPGRADE_POLL_MS);
        elapsed_ms += BL_UPGRADE_POLL_MS;
        if (elapsed_ms == 3000UL) {
            show_upgrade_countdown(7UL);
        } else if (elapsed_ms == 6000UL) {
            show_upgrade_countdown(4UL);
        } else if (elapsed_ms == 9000UL) {
            show_upgrade_countdown(1UL);
        }
    }
    return false;
}

static void wait_normal_boot(void)
{
    uint32_t count;

    /* 普通启动阶段不初始化RS485，所以不会输出任何Bootloader文字。 */
    for (count = 0U; count < BL_NORMAL_BOOT_WAIT_COUNT; count++) {
        led1_toggle();
        delay_1ms(BL_NORMAL_BOOT_STEP_MS);
    }
}

static void stay_in_bootloader(void)
{
    while (1) {
        led1_toggle();
        delay_1ms(100U);
    }
}

static uint16_t init_upgrade_link(const bl_param_t *param)
{
    uint16_t device_id = (uint16_t)param->comm_device_id;
    uint32_t baudrate = bl_param_store_baudrate(param->comm_baud_code);

    bl_usart1_init(baudrate);
    bl_protocol_init();
    return device_id;
}

static void reset_to_bootloader(void)
{
    /* 复位后Bootloader会重新读取升级状态，再决定跳转或停留。 */
    delay_1ms(100U);
    NVIC_SystemReset();
    while (1) {
    }
}

static void mark_install_failed_and_reset(bl_param_t *param,
                                          uint32_t error_code)
{
    param->update_flag = BL_UPDATE_FLAG_FAILED;
    param->last_error = error_code;
    (void)bl_param_store_save(param);
    reset_to_bootloader();
}

static void wait_and_install_app2(bl_param_t *param, uint16_t device_id)
{
    uint32_t error_code;

    OLED_ShowString(0U, 8U, (uint8_t *)"Wait 0503   ", 8U, 1U);
    OLED_Refresh();

    while (!bl_protocol_poll_install(device_id)) {
        delay_1ms(BL_UPGRADE_POLL_MS);
    }

    /* 擦APP1前最后一次检查APP2：长度、CRC32和向量表缺一不可。 */
    if (!bl_upgrade_validate_app2(param->app_size,
                                  param->app_crc32,
                                  &error_code)) {
        bl_protocol_send_install_result(device_id, false);
        mark_install_failed_and_reset(param, error_code);
    }

    /* 发送函数内部等待TC，确认最后一个停止位已经离开RS485后才开始擦Flash。 */
    bl_protocol_send_install_result(device_id, true);
    param->update_flag = BL_UPDATE_FLAG_INSTALLING;
    param->last_error = BL_ERR_NONE;
    if (!bl_param_store_save(param)) {
        mark_install_failed_and_reset(param, BL_ERR_PARAM_INVALID);
    }

    OLED_ShowString(0U, 8U, (uint8_t *)"Installing  ", 8U, 1U);
    OLED_Refresh();
    if (!bl_upgrade_install_app2(param->app_size,
                                 param->app_crc32,
                                 &error_code)) {
        mark_install_failed_and_reset(param, error_code);
    }

    param->update_flag = BL_UPDATE_FLAG_IDLE;
    param->last_error = BL_ERR_NONE;
    if (param->update_counter != 0xFFFFFFFFUL) {
        param->update_counter++;
    }
    if (!bl_param_store_save(param)) {
        mark_install_failed_and_reset(param, BL_ERR_PARAM_INVALID);
    }
    reset_to_bootloader();
}

void System_Init(void)
{
    systick_config();
    led1_init();

    OLED_Init();
    OLED_ShowString(0U, 0U, (uint8_t *)"TEAM:0001", 8U, 1U);
    OLED_ShowString(0U, 8U, (uint8_t *)"Bootloader", 8U, 1U);
    OLED_Refresh();
}

void UsrFunction(void)
{
    bl_param_t param;
    uint16_t device_id;
    uint32_t app_size;
    uint32_t app_crc32;
    uint32_t error_code;

    if (!bl_param_store_load(&param)) {
        /* 首次运行或两份参数均损坏：建立ID=0001、19200、IDLE的安全记录。 */
        (void)bl_param_store_save(&param);
    }

    /* 安装中掉电或已记录失败时，APP1可能不完整，禁止继续尝试跳转。 */
    if ((param.update_flag == BL_UPDATE_FLAG_INSTALLING) ||
        (param.update_flag == BL_UPDATE_FLAG_FAILED)) {
        if (param.update_flag == BL_UPDATE_FLAG_INSTALLING) {
            param.update_flag = BL_UPDATE_FLAG_FAILED;
            param.last_error = BL_ERR_COPY_FAILED;
            (void)bl_param_store_save(&param);
        }
        OLED_ShowString(0U, 8U, (uint8_t *)"Upgrade fail", 8U, 1U);
        OLED_Refresh();
        stay_in_bootloader();
    }

    /* PENDING说明APP2已准备好；复位后仍可继续等待0503，而不用重传固件。 */
    if (param.update_flag == BL_UPDATE_FLAG_PENDING) {
        device_id = init_upgrade_link(&param);
        wait_and_install_app2(&param, device_id);
    }

    if (param.update_flag != BL_UPDATE_FLAG_FAST_UPGRADE) {
        wait_normal_boot();
        bl_jump_to_app1();
        stay_in_bootloader();
    }

    /* FAST_UPGRADE使用APP保存的ID和波特率，修改通信参数后仍能继续升级。 */
    device_id = init_upgrade_link(&param);

    OLED_ShowString(0U, 8U, (uint8_t *)"Upgrade wait", 8U, 1U);
    OLED_Refresh();
    send_text("\r\nusing command to interrupt start Application\r\n");

    if (!wait_prepare_command(device_id)) {
        /* 10秒未收到合法0502：清除FAST_UPGRADE，避免下次复位再次进入升级。 */
        param.update_flag = BL_UPDATE_FLAG_IDLE;
        param.last_error = BL_ERR_NONE;
        (void)bl_param_store_save(&param);
        bl_jump_to_app1();
        stay_in_bootloader();
    }

    OLED_ShowString(0U, 8U, (uint8_t *)"Receiving...", 8U, 1U);
    OLED_Refresh();

    /* 裸bin先落到TEMP，魔术字正确后才复制到APP2；全过程不擦APP1。 */
    if (!bl_upgrade_receive_to_app2(&app_size,
                                    &app_crc32,
                                    &error_code)) {
        param.update_flag = BL_UPDATE_FLAG_IDLE;
        param.last_error = error_code;
        (void)bl_param_store_save(&param);
        bl_protocol_send_prepare_result(device_id, false);
        delay_1ms(100U);
        bl_jump_to_app1();
        stay_in_bootloader();
    }

    /* APP2准备完成后记录大小和CRC，供M16执行完整性校验与安装。 */
    param.update_flag = BL_UPDATE_FLAG_PENDING;
    param.app_size = app_size;
    param.app_crc32 = app_crc32;
    param.last_error = BL_ERR_NONE;
    if (!bl_param_store_save(&param)) {
        /* 若记录PENDING失败，再尝试清回IDLE，避免下次复位误判待安装状态。 */
        param.update_flag = BL_UPDATE_FLAG_IDLE;
        param.last_error = BL_ERR_COPY_FAILED;
        (void)bl_param_store_save(&param);
        bl_protocol_send_prepare_result(device_id, false);
        delay_1ms(100U);
        bl_jump_to_app1();
        stay_in_bootloader();
    }

    bl_protocol_send_prepare_result(device_id, true);
    wait_and_install_app2(&param, device_id);
}

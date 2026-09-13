/*
 * M14补充：处理0501进入Bootloader命令，并在保存升级意图后复位。
 * 文件作用：实现会随里程碑持续增加的业务命令。
 * 当前已负责M05基础命令、M06时间命令、M07/M08采样查询，
 * M10参数、M11自动上报、M12告警，以及M13深度睡眠命令分发。
 */
#include "cimc_command.h"

#include "cimc_app.h"
#include "cimc_power.h"
#include "cimc_protocol_service.h"
#include "cimc_sample.h"
#include "cimc_time.h"
#include "usart.h"
#include "gd32f4xx.h"
#include "systick.h"

#include <string.h>

/* 10条告警每条最多64字节，查询时在BSS中拼接，避免占用函数栈。 */
static char s_alarm_query_text[
    CIMC_ALARM_RECORD_COUNT * CIMC_ALARM_RECORD_TEXT_SIZE + 1U
];

static void send_heartbeat_frame(uint16_t device_id)
{
    /* 心跳应答使用本机ID和命令8888，方便上位机发现设备。 */
    cimc_protocol_service_send_frame(device_id,
                                     CIMC_FRAME_TYPE_HEARTBEAT,
                                     CIMC_CMD_HEARTBEAT_RESPONSE,
                                     0,
                                     0U);
}

static void send_ok_frame(uint16_t device_id, uint16_t command)
{
    uint8_t ok = CIMC_RESPONSE_OK;

    /* 正常执行成功时，响应payload固定为一个字节FF。 */
    cimc_protocol_service_send_frame(device_id,
                                     CIMC_FRAME_TYPE_RESPONSE,
                                     command,
                                     &ok,
                                     1U);
}

static uint32_t payload_get_u32_be(const uint8_t *payload)
{
    /* CIMC线上多字节整数按大端排列：高字节在前。 */
    return ((uint32_t)payload[0] << 24U) |
           ((uint32_t)payload[1] << 16U) |
           ((uint32_t)payload[2] << 8U) |
           (uint32_t)payload[3];
}

static void payload_put_u32_be(uint8_t *payload, uint32_t value)
{
    payload[0] = (uint8_t)(value >> 24U);
    payload[1] = (uint8_t)(value >> 16U);
    payload[2] = (uint8_t)(value >> 8U);
    payload[3] = (uint8_t)value;
}

static uint16_t payload_get_u16_be(const uint8_t *payload)
{
    return (uint16_t)(((uint16_t)payload[0] << 8U) |
                      (uint16_t)payload[1]);
}

static float payload_get_float_be(const uint8_t *payload)
{
    uint32_t float_bits = payload_get_u32_be(payload);
    float value;

    /* 线上4字节先还原为位模式，再用memcpy安全地解释为float。 */
    memcpy(&value, &float_bits, sizeof(value));
    return value;
}

static void payload_put_float_be(uint8_t *payload, float value)
{
    uint32_t float_bits;

    /* memcpy取得IEEE-754位模式，避免把可能未对齐的字节指针强转成float。 */
    memcpy(&float_bits, &value, sizeof(float_bits));
    payload_put_u32_be(payload, float_bits);
}

static void send_float_frame(uint16_t device_id,
                             uint16_t command,
                             float value)
{
    uint8_t float_payload[4];

    payload_put_float_be(float_payload, value);
    cimc_protocol_service_send_frame(device_id,
                                     CIMC_FRAME_TYPE_RESPONSE,
                                     command,
                                     float_payload,
                                     4U);
}

void cimc_command_init(uint16_t device_id)
{
    /* 片内ADC、DAC和PT100片外ADC只初始化一次。 */
    (void)cimc_sample_init();

    /* 先启动RTC，后续0105/0106命令才能设置和读取真实走时。 */
    (void)cimc_time_init();

    /* APP进入业务层后主动上报一次心跳，满足15秒内发现设备。 */
    send_heartbeat_frame(device_id);
}

void cimc_command_handle(const cimc_protocol_frame_t *frame,
                         uint16_t device_id)
{
    /* M10批量阈值应答包含两个float，因此最长payload为8字节。 */
    uint8_t payload[8];

    if (frame == 0) {
        return;
    }

    /* 广播FFFF只用于寻找设备，设备用自己的ID回复心跳。 */
	/*接收对象是广播地址FFFF，即发送给所有设备。
		收到的是“寻找在线设备”的心跳请求。
			请求没有携带额外数据。	*/
    if (frame->type == CIMC_FRAME_TYPE_HEARTBEAT) {
        if ((frame->id == CIMC_DEVICE_ID_BROADCAST) &&
            (frame->command == CIMC_CMD_HEARTBEAT_REQUEST) &&
            (frame->payload_length == 0U)) {
            send_heartbeat_frame(device_id);
        }
        return;
    }

    /* 设备只执行命令帧；应答帧或错误帧不再回复，避免应答循环。 */
    if (frame->type != CIMC_FRAME_TYPE_COMMAND) {
        return;
    }

    /* 除寻找设备外不执行广播命令，避免多个节点同时应答。 */
    if (frame->id == CIMC_DEVICE_ID_BROADCAST) {
        return;
    }

    /* 自动上报占用RS485期间，只接受停止命令；其他普通命令保持静默。 */
    if (cimc_auto_report_is_active() &&
        (frame->command != CIMC_CMD_STOP_AUTO_REPORT)) {
        return;
    }

    switch (frame->command) {
    case CIMC_CMD_REBOOT:
        if (frame->payload_length != 0U) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        /* 先等待成功帧完全发出，再留50ms给上位机，最后软件复位。 */
        send_ok_frame(device_id, frame->command);
        delay_1ms(50U);
        NVIC_SystemReset();
        break;

    case CIMC_CMD_GET_FIRMWARE_VERSION:
        if (frame->payload_length != 0U) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        payload[0] = CIMC_VERSION_MAJOR;
        payload[1] = CIMC_VERSION_MINOR;
        payload[2] = CIMC_VERSION_PATCH;
        payload[3] = CIMC_VERSION_BUILD;
        cimc_protocol_service_send_frame(device_id,
                                         CIMC_FRAME_TYPE_RESPONSE,
                                         frame->command,
                                         payload,
                                         4U);
        break;

    case CIMC_CMD_SET_UTC:
        /* 设置时间必须携带4字节大端UTC秒，多一个或少一个都拒绝。 */
        if ((frame->payload_length != 4U) ||
            !cimc_set_utc(payload_get_u32_be(frame->payload))) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        send_ok_frame(device_id, frame->command);
        break;

    case CIMC_CMD_GET_UTC:
    {
        uint32_t utc;

        if ((frame->payload_length != 0U) ||
            !cimc_time_get_utc(&utc)) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        payload_put_u32_be(payload, utc);
        cimc_protocol_service_send_frame(device_id,
                                         CIMC_FRAME_TYPE_RESPONSE,
                                         frame->command,
                                         payload,
                                         4U);
        break;
    }

    case CIMC_CMD_GET_DEVICE_ID:
        if (frame->payload_length != 0U) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        /* ID是16位字段，按题目要求把高字节放在前面。 */
        payload[0] = (uint8_t)(device_id >> 8U);
        payload[1] = (uint8_t)device_id;
        cimc_protocol_service_send_frame(device_id,
                                         CIMC_FRAME_TYPE_RESPONSE,
                                         frame->command,
                                         payload,
                                         2U);
        break;

    case CIMC_CMD_GET_BAUD_CODE:
        if (frame->payload_length != 0U) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        /* 返回当前保存的波特率代码，而不是固定写死默认值13。 */
        payload[0] = cimc_get_baud_code();
        cimc_protocol_service_send_frame(device_id,
                                         CIMC_FRAME_TYPE_RESPONSE,
                                         frame->command,
                                         payload,
                                         1U);
        break;

    case CIMC_CMD_SET_DEVICE_ID:
    {
        uint16_t new_id;

        if (frame->payload_length != 2U) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        new_id = payload_get_u16_be(frame->payload);
        /* 只有参数范围正确且Flash保存成功，才确认修改成功。 */
        if (!cimc_set_device_id(new_id)) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        /* 题目规定设置ID成功后，成功帧立即使用新ID。 */
        send_ok_frame(new_id, frame->command);
        break;
    }

    case CIMC_CMD_SET_BAUD_CODE:
    {
        uint8_t new_code;
        uint32_t new_baudrate;

        if (frame->payload_length != 1U) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        new_code = frame->payload[0];
        new_baudrate = cimc_baud_code_to_value(new_code);
        if ((new_baudrate == 0UL) || !cimc_set_baud_code(new_code)) {
            cimc_protocol_service_send_error(device_id);
            break;
        }

        /* RS485发送函数会等待TC，确保成功帧按旧波特率完整离开发送器。 */
        send_ok_frame(device_id, frame->command);
        bsp_usart1_set_baudrate(new_baudrate);
        break;
    }

    case CIMC_CMD_GET_CH0:
        if (frame->payload_length != 0U) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        /* 查询返回的是PC0实际采样电压乘CH0变比，不是12位ADC原始码。 */
        send_float_frame(device_id, frame->command, cimc_get_ch0_value());
        break;

    case CIMC_CMD_GET_CH1:
        if (frame->payload_length != 0U) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        /* CH1读取PC1，验证PA4 DAC输出是否真的到达ADC输入。 */
        send_float_frame(device_id, frame->command, cimc_get_ch1_value());
        break;

    case CIMC_CMD_GET_CH2:
        if (frame->payload_length != 0U) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        /* CH2返回4字节摄氏温度；开路使用999.99f受控故障值。 */
        send_float_frame(device_id, frame->command, cimc_get_ch2_value());
        break;

    case CIMC_CMD_SET_CH0_RATIO:
        if ((frame->payload_length != 4U) ||
            !cimc_set_ratio(CIMC_CHANNEL_CH0,
                            payload_get_float_be(frame->payload))) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        send_ok_frame(device_id, frame->command);
        break;

    case CIMC_CMD_SET_CH1_RATIO:
        if ((frame->payload_length != 4U) ||
            !cimc_set_ratio(CIMC_CHANNEL_CH1,
                            payload_get_float_be(frame->payload))) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        send_ok_frame(device_id, frame->command);
        break;

    case CIMC_CMD_SET_REPORT_INTERVAL:
        if ((frame->payload_length != 1U) ||
            !cimc_set_report_interval_code(frame->payload[0])) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        /* M10只保存间隔；M11的非阻塞任务会真正按此间隔自动上报。 */
        send_ok_frame(device_id, frame->command);
        break;

    case CIMC_CMD_SET_DAC:
    {
        uint16_t dac_raw;

        if (frame->payload_length != 2U) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        dac_raw = payload_get_u16_be(frame->payload);
        /* 业务接口内部只接受12位范围0~4095，越界就返回失败。 */
        if (!cimc_set_dac_raw(dac_raw)) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        send_ok_frame(device_id, frame->command);
        break;
    }

    case CIMC_CMD_START_AUTO_REPORT:
        if (frame->payload_length != 0U) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        /* 这里只切换状态；runtime任务会在本轮主循环立即发送首帧。 */
        cimc_auto_report_start();
        break;

    case CIMC_CMD_STOP_AUTO_REPORT:
        if (frame->payload_length != 0U) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        cimc_auto_report_stop();
        send_ok_frame(device_id, frame->command);
        break;

    case CIMC_CMD_ENTER_DEEP_SLEEP:
    {
        static const char wakeup_text[] = "instrument wakeup\r\n";

        if (frame->payload_length != 0U) {
            cimc_protocol_service_send_error(device_id);
            break;
        }

        /* send_ok_frame内部等待USART TC，确保成功帧发完后才关闭串口。 */
        send_ok_frame(device_id, frame->command);
        if (!cimc_power_enter_deep_sleep()) {
            /* RTC唤醒源准备失败时不睡眠，并明确返回错误。 */
            cimc_protocol_service_send_error(device_id);
            break;
        }

        /* 唤醒提示按题目要求发送纯文本，不再套CIMC协议帧。 */
        cimc_protocol_service_send_text(wakeup_text,
                                        (uint16_t)(sizeof(wakeup_text) - 1U));
        break;
    }

    case CIMC_CMD_ENTER_BOOTLOADER:
        if (frame->payload_length != 0U) {
            cimc_protocol_service_send_error(device_id);
            break;
        }

        /* 先把0501成功帧发完，再写升级标志；保存失败则留在APP并补发错误帧。 */
        send_ok_frame(device_id, frame->command);
        if (!cimc_request_bootloader()) {
            cimc_protocol_service_send_error(device_id);
            break;
        }

        /* 给上位机留出观察成功应答的时间，然后复位并从0x08000000进入Bootloader。 */
        delay_1ms(1000U);
        NVIC_SystemReset();
        break;

    case CIMC_CMD_GET_THRESHOLDS:
        if (frame->payload_length != 0U) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        /* 批量查询固定返回CH0和CH1两个大端float，共8字节。 */
        payload_put_float_be(&payload[0],
                             cimc_get_threshold(CIMC_CHANNEL_CH0));
        payload_put_float_be(&payload[4],
                             cimc_get_threshold(CIMC_CHANNEL_CH1));
        cimc_protocol_service_send_frame(device_id,
                                         CIMC_FRAME_TYPE_RESPONSE,
                                         frame->command,
                                         payload,
                                         8U);
        break;

    case CIMC_CMD_GET_CH0_THRESHOLD:
        if (frame->payload_length != 0U) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        send_float_frame(device_id, frame->command,
                         cimc_get_threshold(CIMC_CHANNEL_CH0));
        break;

    case CIMC_CMD_GET_CH1_THRESHOLD:
        if (frame->payload_length != 0U) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        send_float_frame(device_id, frame->command,
                         cimc_get_threshold(CIMC_CHANNEL_CH1));
        break;

    case CIMC_CMD_GET_CH2_THRESHOLD:
        if (frame->payload_length != 0U) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        send_float_frame(device_id, frame->command,
                         cimc_get_threshold(CIMC_CHANNEL_CH2));
        break;

    case CIMC_CMD_SET_CH0_THRESHOLD:
        if ((frame->payload_length != 4U) ||
            !cimc_set_threshold(CIMC_CHANNEL_CH0,
                                payload_get_float_be(frame->payload))) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        send_ok_frame(device_id, frame->command);
        break;

    case CIMC_CMD_SET_CH1_THRESHOLD:
        if ((frame->payload_length != 4U) ||
            !cimc_set_threshold(CIMC_CHANNEL_CH1,
                                payload_get_float_be(frame->payload))) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        send_ok_frame(device_id, frame->command);
        break;

    case CIMC_CMD_SET_CH2_THRESHOLD:
        if ((frame->payload_length != 4U) ||
            !cimc_set_threshold(CIMC_CHANNEL_CH2,
                                payload_get_float_be(frame->payload))) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        send_ok_frame(device_id, frame->command);
        break;

    case CIMC_CMD_SET_ALARM_MODE:
        if ((frame->payload_length != 1U) ||
            !cimc_alarm_set_mode(frame->payload[0])) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        /* 01主动输出，02仅保存；模式已写入Flash后才回复成功。 */
        send_ok_frame(device_id, frame->command);
        break;

    case CIMC_CMD_GET_ALARM_RECORDS:
    {
        uint16_t text_length;

        if (frame->payload_length != 0U) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        text_length = cimc_alarm_format_recent(s_alarm_query_text,
                                               sizeof(s_alarm_query_text));
        if (text_length == 0U) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        /* 此命令的回复是可读文本，不加帧头、CRC和帧尾。 */
        cimc_protocol_service_send_text(s_alarm_query_text, text_length);
        break;
    }

    case CIMC_CMD_CLEAR_ALARM_RECORDS:
        if ((frame->payload_length != 0U) || !cimc_alarm_clear()) {
            cimc_protocol_service_send_error(device_id);
            break;
        }
        send_ok_frame(device_id, frame->command);
        break;

    default:
        /* 未知命令或尚未开发到的命令统一返回错误帧。 */
        cimc_protocol_service_send_error(device_id);
        break;
    }
}

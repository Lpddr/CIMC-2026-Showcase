/*
 * 文件作用：通信流程,管理RS485接收流程。
 * 负责等待DMA数据结束、调用协议解析、处理错误并把合法帧交给业务层。
 */
#include "cimc_protocol_service.h"

#include "cimc_app.h"
#include "cimc_command.h"
#include "cimc_protocol.h"
#include "usart.h"

/* 连续两次接收长度不变，就认为当前一批ASCII字符已经结束。 */
static uint32_t s_previous_rx_length;
static uint8_t s_rx_idle_checks;

static uint8_t frame_type_is_known(uint8_t type)
{
    return (uint8_t)((type == CIMC_FRAME_TYPE_COMMAND) ||
                     (type == CIMC_FRAME_TYPE_RESPONSE) ||
                     (type == CIMC_FRAME_TYPE_HEARTBEAT) ||
                     (type == CIMC_FRAME_TYPE_ERROR));
}

void cimc_protocol_service_send_frame(uint16_t id,
                                      uint8_t type,
                                      uint16_t command,
                                      const uint8_t *payload,
                                      uint8_t payload_length)
{
    uint8_t ascii[CIMC_PROTOCOL_MAX_ASCII_SIZE];
    uint16_t ascii_length = 0U;

    /* 业务层只提供字段；协议层统一完成大端组帧、CRC和ASCII编码。 */
    if (cimc_protocol_build_ascii(id,
                                  type,
                                  command,
                                  payload,
                                  payload_length,
                                  ascii,
                                  sizeof(ascii),
                                  &ascii_length) == CIMC_PROTOCOL_OK) {
        usart1_rs485_send_data(ascii, ascii_length);
    }
}

void cimc_protocol_service_send_error(uint16_t device_id)
{
    /* 统一错误帧：类型FF、命令EEEE、无payload。 */
    cimc_protocol_service_send_frame(device_id,
                                     CIMC_FRAME_TYPE_ERROR,
                                     CIMC_CMD_ERROR,
                                     0,
                                     0U);
}

void cimc_protocol_service_send_text(const char *text, uint16_t length)
{
    if ((text == 0) || (length == 0U)) {
        return;
    }
    usart1_rs485_send_data((const uint8_t *)text, length);
}

static void process_received_ascii(uint16_t ascii_length, uint16_t device_id)
{
    cimc_protocol_frame_t frame;
    cimc_protocol_status_t status;

    /* M04公共解析层完成ASCII、长度、版本、CRC和ID检查。 */
    status = cimc_protocol_parse_ascii(usart1_rxbuffer,
                                       ascii_length,
                                       device_id,
                                       &frame);

    if (status == CIMC_PROTOCOL_NOT_FOR_THIS_DEVICE) {
        /* 其他设备的ID不是错误：只记录调试信息，RS485保持静默。 */
        debug_usart_write("[M04] other id ignored\r\n");
        return;
    }

    if (status != CIMC_PROTOCOL_OK) {
        cimc_protocol_service_send_error(device_id);
        debug_usart_write("[M04] invalid frame\r\n");
        return;
    }

    if (frame_type_is_known(frame.type) == 0U) {
        cimc_protocol_service_send_error(device_id);
        debug_usart_write("[M04] unknown frame type\r\n");
        return;
    }

    /* 只有公共校验全部通过，帧才会进入经常变化的业务命令层。 */
    cimc_command_handle(&frame, device_id);
    debug_usart_write("[CIMC] frame handled\r\n");
}

void cimc_protocol_init(void)
{
    uint32_t baudrate;

    /* 先从Flash加载参数；损坏或首次上电时，参数模块会恢复安全默认值。 */
    if (!cimc_app_init()) {
        debug_usart_write("[M09] parameter save failed, RAM defaults used\r\n");
    }

    /* USART1底层已建立，此处把保存的波特率真正应用到通信外设。 */
    baudrate = cimc_baud_code_to_value(cimc_get_baud_code());
    bsp_usart1_set_baudrate(baudrate);

    /* 初始化通信流程状态并准备第一轮DMA接收。 */
    s_previous_rx_length = 0U;
    s_rx_idle_checks = 0U;
    bsp_usart1_dma_rearm();

    /* 心跳和后续协议应答都使用Flash中加载出的当前设备ID。 */
    cimc_command_init(cimc_get_device_id());
}

void cimc_protocol_task(uint16_t device_id)
{
    uint32_t current_length = bsp_usart1_dma_received_len();

    /* M09以后以参数模块为唯一ID来源；参数更新后无需改协议代码。 */
    device_id = cimc_get_device_id();

    if (current_length == 0U) {
        s_previous_rx_length = 0U;
        s_rx_idle_checks = 0U;
        return;
    }

    /* DMA缓冲区满说明本批数据过长，报错后立即开始下一轮接收。 */
    if (current_length >= RS485_RX_BUFFER_SIZE) {
        cimc_protocol_service_send_error(device_id);
        bsp_usart1_dma_rearm();
        s_previous_rx_length = 0U;
        s_rx_idle_checks = 0U;
        return;
    }

    /* 长度还在增加，说明发送未结束；保存新长度并继续等待。 */
    if (current_length != s_previous_rx_length) {
        s_previous_rx_length = current_length;
        s_rx_idle_checks = 0U;
        return;
    }

    /* 主循环每10ms调用；连续两次不变约等于20ms安静时间。 */
    s_rx_idle_checks++;
    if (s_rx_idle_checks < 2U) {
        return;
    }

    process_received_ascii((uint16_t)current_length, device_id);
    bsp_usart1_dma_rearm();
    s_previous_rx_length = 0U;
    s_rx_idle_checks = 0U;
}

bool cimc_protocol_rx_busy(void)
{
    return bsp_usart1_dma_received_len() != 0UL;
}

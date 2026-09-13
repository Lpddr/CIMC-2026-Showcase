/*
 * 文件作用：初始化Bootloader使用的USART1、RS485方向脚PE8和DMA0通道5。
 * 发送完成必须等待TC，再把PE8切回接收，避免最后一个字节尚未发完就截断。
 */
#include "usart.h"

#include <string.h>

uint8_t bl_usart1_rxbuffer[BL_RS485_RX_BUFFER_SIZE];

void bl_usart1_dma_rearm(void)
{
    dma_channel_disable(BL_RS485_RX_DMA, BL_RS485_RX_DMA_CHANNEL);
    dma_flag_clear(BL_RS485_RX_DMA, BL_RS485_RX_DMA_CHANNEL, DMA_FLAG_FTF);
    memset(bl_usart1_rxbuffer, 0, sizeof(bl_usart1_rxbuffer));
    dma_transfer_number_config(BL_RS485_RX_DMA, BL_RS485_RX_DMA_CHANNEL,
                               BL_RS485_RX_BUFFER_SIZE);
    dma_channel_enable(BL_RS485_RX_DMA, BL_RS485_RX_DMA_CHANNEL);
}

uint32_t bl_usart1_dma_received_len(void)
{
    /* 已接收数量 = 缓冲区总长度 - DMA尚未搬运的数量。 */
    return BL_RS485_RX_BUFFER_SIZE -
           dma_transfer_number_get(BL_RS485_RX_DMA,
                                   BL_RS485_RX_DMA_CHANNEL);
}

void bl_usart1_init(uint32_t baudrate)
{
    dma_single_data_parameter_struct dma_init;
    uint32_t usart_pins = BL_RS485_USART_TX_PIN | BL_RS485_USART_RX_PIN;

    rcu_periph_clock_enable(BL_RS485_DIR_PORT_RCU);
    gpio_mode_set(BL_RS485_DIR_PORT, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE,
                  BL_RS485_DIR_PIN);
    gpio_output_options_set(BL_RS485_DIR_PORT, GPIO_OTYPE_PP,
                            GPIO_OSPEED_50MHZ, BL_RS485_DIR_PIN);
    BL_RS485_RX_ENABLE();

    rcu_periph_clock_enable(BL_RS485_RX_DMA_RCU);
    dma_deinit(BL_RS485_RX_DMA, BL_RS485_RX_DMA_CHANNEL);
    dma_single_data_para_struct_init(&dma_init);
    dma_init.direction = DMA_PERIPH_TO_MEMORY;
    dma_init.memory0_addr = (uint32_t)bl_usart1_rxbuffer;
    dma_init.memory_inc = DMA_MEMORY_INCREASE_ENABLE;
    dma_init.number = BL_RS485_RX_BUFFER_SIZE;
    dma_init.periph_addr = BL_RS485_RDATA_ADDRESS;
    dma_init.periph_inc = DMA_PERIPH_INCREASE_DISABLE;
    dma_init.periph_memory_width = DMA_PERIPH_WIDTH_8BIT;
    dma_init.priority = DMA_PRIORITY_HIGH;
    dma_single_data_mode_init(BL_RS485_RX_DMA, BL_RS485_RX_DMA_CHANNEL,
                              &dma_init);
    dma_circulation_disable(BL_RS485_RX_DMA, BL_RS485_RX_DMA_CHANNEL);
    dma_channel_subperipheral_select(BL_RS485_RX_DMA,
                                     BL_RS485_RX_DMA_CHANNEL,
                                     BL_RS485_RX_DMA_SUBPERI);

    rcu_periph_clock_enable(RCU_USART1);
    rcu_periph_clock_enable(BL_RS485_USART_PORT_RCU);
    gpio_af_set(BL_RS485_USART_PORT, BL_RS485_USART_AF, usart_pins);
    gpio_mode_set(BL_RS485_USART_PORT, GPIO_MODE_AF, GPIO_PUPD_PULLUP,
                  usart_pins);
    gpio_output_options_set(BL_RS485_USART_PORT, GPIO_OTYPE_PP,
                            GPIO_OSPEED_50MHZ, usart_pins);

    usart_deinit(BL_RS485_USART);
    usart_baudrate_set(BL_RS485_USART, baudrate);
    usart_parity_config(BL_RS485_USART, USART_PM_NONE);
    usart_word_length_set(BL_RS485_USART, USART_WL_8BIT);
    usart_stop_bit_set(BL_RS485_USART, USART_STB_1BIT);
    usart_receive_config(BL_RS485_USART, USART_RECEIVE_ENABLE);
    usart_transmit_config(BL_RS485_USART, USART_TRANSMIT_ENABLE);
    usart_dma_receive_config(BL_RS485_USART, USART_RECEIVE_DMA_ENABLE);
    usart_enable(BL_RS485_USART);

    bl_usart1_dma_rearm();
}

void bl_usart1_send_data(const uint8_t *data, uint16_t length)
{
    uint16_t index;

    if ((data == 0) || (length == 0U)) {
        return;
    }

    BL_RS485_TX_ENABLE();
    __NOP();
    __NOP();
    __NOP();
    __NOP();

    for (index = 0U; index < length; index++) {
        usart_data_transmit(BL_RS485_USART, data[index]);
        while (RESET == usart_flag_get(BL_RS485_USART, USART_FLAG_TBE)) {
        }
    }

    /* TC表示最后一位也离开了发送引脚；此后才允许切回RS485接收方向。 */
    while (RESET == usart_flag_get(BL_RS485_USART, USART_FLAG_TC)) {
    }
    BL_RS485_RX_ENABLE();
}

#include "usart.h"
#include <string.h>

uint8_t usart1_rxbuffer[RS485_RX_BUFFER_SIZE];

static void usart_gpio_config(uint32_t port, rcu_periph_enum port_rcu,
                              uint32_t tx_pin, uint32_t rx_pin, uint32_t af)
{
    uint32_t pins = tx_pin | rx_pin;

    rcu_periph_clock_enable(port_rcu);
    gpio_af_set(port, af, pins);
    gpio_mode_set(port, GPIO_MODE_AF, GPIO_PUPD_PULLUP, pins);
    gpio_output_options_set(port, GPIO_OTYPE_PP, GPIO_OSPEED_50MHZ, pins);
}

void bsp_usart0_init(void)
{
    rcu_periph_clock_enable(RCU_USART0);
    usart_gpio_config(DEBUG_USART_PORT, DEBUG_USART_PORT_RCU,
                      DEBUG_USART_TX_PIN, DEBUG_USART_RX_PIN, DEBUG_USART_AF);

    usart_deinit(DEBUG_USART);
    usart_baudrate_set(DEBUG_USART, DEBUG_USART_BAUDRATE);
    usart_parity_config(DEBUG_USART, USART_PM_NONE);
    usart_word_length_set(DEBUG_USART, USART_WL_8BIT);
    usart_stop_bit_set(DEBUG_USART, USART_STB_1BIT);
    usart_receive_config(DEBUG_USART, USART_RECEIVE_ENABLE);
    usart_transmit_config(DEBUG_USART, USART_TRANSMIT_ENABLE);
    usart_enable(DEBUG_USART);
}

void debug_usart_write(const char *text)
{
    if (text == 0) {
        return;
    }

    while (*text != '\0') {
        usart_data_transmit(DEBUG_USART, (uint8_t)*text);
        while (RESET == usart_flag_get(DEBUG_USART, USART_FLAG_TBE)) {
        }
        text++;
    }

    while (RESET == usart_flag_get(DEBUG_USART, USART_FLAG_TC)) {
    }
}

void bsp_usart1_dma_rearm(void)
{
    dma_channel_disable(RS485_RX_DMA, RS485_RX_DMA_CHANNEL);
    dma_flag_clear(RS485_RX_DMA, RS485_RX_DMA_CHANNEL, DMA_FLAG_FTF);
    memset(usart1_rxbuffer, 0, sizeof(usart1_rxbuffer));
    dma_transfer_number_config(RS485_RX_DMA, RS485_RX_DMA_CHANNEL,
                               RS485_RX_BUFFER_SIZE);
    dma_channel_enable(RS485_RX_DMA, RS485_RX_DMA_CHANNEL);
}

uint32_t bsp_usart1_dma_received_len(void)
{
    return RS485_RX_BUFFER_SIZE -
           dma_transfer_number_get(RS485_RX_DMA, RS485_RX_DMA_CHANNEL);
}

void bsp_usart1_init(void)
{
    dma_single_data_parameter_struct dma_init;

    rcu_periph_clock_enable(RS485_DIR_PORT_RCU);
    gpio_mode_set(RS485_DIR_PORT, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE,
                  RS485_DIR_PIN);
    gpio_output_options_set(RS485_DIR_PORT, GPIO_OTYPE_PP,
                            GPIO_OSPEED_50MHZ, RS485_DIR_PIN);
    RS485_RX_ENABLE();

    rcu_periph_clock_enable(RS485_RX_DMA_RCU);
    dma_deinit(RS485_RX_DMA, RS485_RX_DMA_CHANNEL);
    dma_single_data_para_struct_init(&dma_init);
    dma_init.direction = DMA_PERIPH_TO_MEMORY;
    dma_init.memory0_addr = (uint32_t)usart1_rxbuffer;
    dma_init.memory_inc = DMA_MEMORY_INCREASE_ENABLE;
    dma_init.number = RS485_RX_BUFFER_SIZE;
    dma_init.periph_addr = RS485_RDATA_ADDRESS;
    dma_init.periph_inc = DMA_PERIPH_INCREASE_DISABLE;
    dma_init.periph_memory_width = DMA_PERIPH_WIDTH_8BIT;
    dma_init.priority = DMA_PRIORITY_HIGH;
    dma_single_data_mode_init(RS485_RX_DMA, RS485_RX_DMA_CHANNEL, &dma_init);
    dma_circulation_disable(RS485_RX_DMA, RS485_RX_DMA_CHANNEL);
    dma_channel_subperipheral_select(RS485_RX_DMA, RS485_RX_DMA_CHANNEL,
                                     RS485_RX_DMA_SUBPERI);
    dma_channel_enable(RS485_RX_DMA, RS485_RX_DMA_CHANNEL);

    rcu_periph_clock_enable(RCU_USART1);
    usart_gpio_config(RS485_USART_PORT, RS485_USART_PORT_RCU,
                      RS485_USART_TX_PIN, RS485_USART_RX_PIN, RS485_USART_AF);

    usart_deinit(RS485_USART);
    usart_baudrate_set(RS485_USART, RS485_USART_DEFAULT_BAUDRATE);
    usart_parity_config(RS485_USART, USART_PM_NONE);
    usart_word_length_set(RS485_USART, USART_WL_8BIT);
    usart_stop_bit_set(RS485_USART, USART_STB_1BIT);
    usart_receive_config(RS485_USART, USART_RECEIVE_ENABLE);
    usart_transmit_config(RS485_USART, USART_TRANSMIT_ENABLE);
    usart_dma_receive_config(RS485_USART, USART_RECEIVE_DMA_ENABLE);
    usart_enable(RS485_USART);
}

void bsp_usart1_set_baudrate(uint32_t baudrate)
{
    usart_disable(RS485_USART);
    usart_baudrate_set(RS485_USART, baudrate);
    usart_enable(RS485_USART);
    bsp_usart1_dma_rearm();
}

void usart1_rs485_send_data(const uint8_t *data, uint16_t len)
{
    uint16_t index;

    if ((data == 0) || (len == 0U)) {
        return;
    }

    RS485_TX_ENABLE();
    __NOP();
    __NOP();
    __NOP();
    __NOP();

    for (index = 0U; index < len; index++) {
        usart_data_transmit(RS485_USART, data[index]);
        while (RESET == usart_flag_get(RS485_USART, USART_FLAG_TBE)) {
        }
    }

    while (RESET == usart_flag_get(RS485_USART, USART_FLAG_TC)) {
    }
    RS485_RX_ENABLE();
}

#ifndef DRIVER_USART_H
#define DRIVER_USART_H

#include "gd32f4xx.h"
#include <stdint.h>

#define DEBUG_USART                    USART0
#define DEBUG_USART_BAUDRATE           115200U
#define DEBUG_USART_PORT               GPIOA
#define DEBUG_USART_PORT_RCU           RCU_GPIOA
#define DEBUG_USART_TX_PIN             GPIO_PIN_9
#define DEBUG_USART_RX_PIN             GPIO_PIN_10
#define DEBUG_USART_AF                 GPIO_AF_7

#define RS485_USART                    USART1
#define RS485_USART_DEFAULT_BAUDRATE   19200U
#define RS485_USART_PORT               GPIOD
#define RS485_USART_PORT_RCU           RCU_GPIOD
#define RS485_USART_TX_PIN             GPIO_PIN_5
#define RS485_USART_RX_PIN             GPIO_PIN_6
#define RS485_USART_AF                 GPIO_AF_7

#define RS485_DIR_PORT                 GPIOE
#define RS485_DIR_PIN                  GPIO_PIN_8
#define RS485_DIR_PORT_RCU             RCU_GPIOE
#define RS485_TX_ENABLE()              gpio_bit_set(RS485_DIR_PORT, RS485_DIR_PIN)
#define RS485_RX_ENABLE()              gpio_bit_reset(RS485_DIR_PORT, RS485_DIR_PIN)

#define RS485_RX_DMA                   DMA0
#define RS485_RX_DMA_RCU               RCU_DMA0
#define RS485_RX_DMA_CHANNEL           DMA_CH5
#define RS485_RX_DMA_SUBPERI           DMA_SUBPERI4
#define RS485_RX_BUFFER_SIZE           256U
#define RS485_RDATA_ADDRESS            ((uint32_t)&USART_DATA(RS485_USART))

extern uint8_t usart1_rxbuffer[RS485_RX_BUFFER_SIZE];

void bsp_usart0_init(void);
void debug_usart_write(const char *text);
void bsp_usart1_init(void);
void bsp_usart1_set_baudrate(uint32_t baudrate);
uint32_t bsp_usart1_dma_received_len(void);
void bsp_usart1_dma_rearm(void);
void usart1_rs485_send_data(const uint8_t *data, uint16_t len);

#endif

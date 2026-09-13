/*
 * 文件作用：提供Bootloader阶段的USART1/RS485收发和DMA接收接口。
 * M14只使用最少接口；后续M15固件接收继续复用本驱动。
 */
#ifndef BOOTLOADER_DRIVER_USART_H
#define BOOTLOADER_DRIVER_USART_H

#include "gd32f4xx.h"
#include <stdint.h>

#define BL_RS485_USART                    USART1
#define BL_RS485_USART_PORT               GPIOD
#define BL_RS485_USART_PORT_RCU           RCU_GPIOD
#define BL_RS485_USART_TX_PIN             GPIO_PIN_5
#define BL_RS485_USART_RX_PIN             GPIO_PIN_6
#define BL_RS485_USART_AF                 GPIO_AF_7

#define BL_RS485_DIR_PORT                 GPIOE
#define BL_RS485_DIR_PIN                  GPIO_PIN_8
#define BL_RS485_DIR_PORT_RCU             RCU_GPIOE
#define BL_RS485_TX_ENABLE()              gpio_bit_set(BL_RS485_DIR_PORT, BL_RS485_DIR_PIN)
#define BL_RS485_RX_ENABLE()              gpio_bit_reset(BL_RS485_DIR_PORT, BL_RS485_DIR_PIN)

#define BL_RS485_RX_DMA                   DMA0
#define BL_RS485_RX_DMA_RCU               RCU_DMA0
#define BL_RS485_RX_DMA_CHANNEL           DMA_CH5
#define BL_RS485_RX_DMA_SUBPERI           DMA_SUBPERI4
#define BL_RS485_RX_BUFFER_SIZE           256U
#define BL_RS485_RDATA_ADDRESS            ((uint32_t)&USART_DATA(BL_RS485_USART))

extern uint8_t bl_usart1_rxbuffer[BL_RS485_RX_BUFFER_SIZE];

void bl_usart1_init(uint32_t baudrate);
uint32_t bl_usart1_dma_received_len(void);
void bl_usart1_dma_rearm(void);
void bl_usart1_send_data(const uint8_t *data, uint16_t length);

#endif /* BOOTLOADER_DRIVER_USART_H */

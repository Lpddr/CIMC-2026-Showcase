/*
 * 文件作用：声明GD30AD3344片外16位ADC的SPI接口和量程配置。
 * 本层只负责“配置器件、读取原始码、换算输入电压”，不处理PT100温度公式。
 */
#ifndef BSP_GD30AD3344_H
#define BSP_GD30AD3344_H

#include <stdbool.h>
#include <stdint.h>

#include "gd32f4xx.h"
#include "gd32f4xx_dma.h"
#include "gd32f4xx_gpio.h"
#include "gd32f4xx_rcu.h"
#include "gd32f4xx_spi.h"

#define GD30_SPI               SPI3
#define GD30_SPI_RCU           RCU_SPI3
#define GD30_SPI_PORT          GPIOE
#define GD30_SPI_PORT_RCU      RCU_GPIOE
#define GD30_SPI_SCK           GPIO_PIN_12
#define GD30_SPI_MISO          GPIO_PIN_13
#define GD30_SPI_MOSI          GPIO_PIN_14
#define GD30_SPI_AF            GPIO_AF_5

#define GD30_CS_PORT           GPIOE
#define GD30_CS_PORT_RCU       RCU_GPIOE
#define GD30_CS_PIN            GPIO_PIN_10
#define GD30_CS_LOW()          gpio_bit_reset(GD30_CS_PORT, GD30_CS_PIN)
#define GD30_CS_HIGH()         gpio_bit_set(GD30_CS_PORT, GD30_CS_PIN)

#define GD30_DMA               DMA1
#define GD30_DMA_RCU           RCU_DMA1
#define GD30_DMA_CHANNEL_RX    DMA_CH0
#define GD30_DMA_CHANNEL_TX    DMA_CH1
#define GD30_DMA_SUBPERI       DMA_SUBPERI4
#define GD30_SPIMODE           SPI_CK_PL_LOW_PH_2EDGE

/* 防止DMA异常时永久停在等待循环中；这是循环上限，不是精确毫秒计时。 */
#define GD30_DMA_POLL_LIMIT    200000UL

typedef struct {
    uint16_t SS         : 1;
    uint16_t MUX        : 3;
    uint16_t PGA        : 3;
    uint16_t MODE       : 1;
    uint16_t DR         : 3;
    uint16_t RESERVED_1 : 1;
    uint16_t PULL_UP_EN : 1;
    uint16_t NOP        : 2;
    uint16_t RESERVED   : 1;
} GD30AD3344;

typedef enum {
    GD30AD3344_Channel_0 = 0,
    GD30AD3344_Channel_1 = 1,
    GD30AD3344_Channel_2 = 2,
    GD30AD3344_Channel_3 = 3,
    GD30AD3344_Channel_4 = 4,
    GD30AD3344_Channel_5 = 5,
    GD30AD3344_Channel_6 = 6,
    GD30AD3344_Channel_7 = 7,
} GD30AD3344_Channel_TypeDef;

typedef enum {
    GD30AD3344_PGA_6V144    = 0,
    GD30AD3344_PGA_4V096    = 1,
    GD30AD3344_PGA_2V048    = 2,
    GD30AD3344_PGA_1V024    = 3,
    GD30AD3344_PGA_0V512    = 4,
    GD30AD3344_PGA_0V256    = 5,
    GD30AD3344_PGA_0V064    = 6,
    GD30AD3344_PGA_RESERVED = 7,
} GD30AD3344_PGA_TypeDef;

#define GD30AD3344_OS_DISABLE            0U
#define GD30AD3344_MUX_AIN0_GND          GD30AD3344_Channel_4
#define GD30AD3344_MODE_CONTINUOUS       0U
#define GD30AD3344_DR_25SPS              2U
#define GD30AD3344_RESERVED_0            0U
#define GD30AD3344_RESERVED_1            1U
#define GD30AD3344_PULL_UP_DISABLE       0U
#define GD30AD3344_NOP_VALID_UPDATE      1U

#define GD30AD3344_InitStruct_Value ((uint16_t)((GD30AD3344_InitStruct.SS         << 15) | \
                                                (GD30AD3344_InitStruct.MUX        << 12) | \
                                                (GD30AD3344_InitStruct.PGA        <<  9) | \
                                                (GD30AD3344_InitStruct.MODE       <<  8) | \
                                                (GD30AD3344_InitStruct.DR         <<  5) | \
                                                (GD30AD3344_InitStruct.RESERVED_1 <<  4) | \
                                                (GD30AD3344_InitStruct.PULL_UP_EN <<  3) | \
                                                (GD30AD3344_InitStruct.NOP        <<  1) | \
                                                (GD30AD3344_InitStruct.RESERVED   <<  0)))

extern GD30AD3344 GD30AD3344_InitStruct;

bool bsp_gd30ad3344_init(void);
bool GD30AD3344_Init(void);
bool GD30AD3344_AD_Read(GD30AD3344_Channel_TypeDef ch,
                        GD30AD3344_PGA_TypeDef ref,
                        int16_t *raw,
                        float *voltage);

#endif /* BSP_GD30AD3344_H */

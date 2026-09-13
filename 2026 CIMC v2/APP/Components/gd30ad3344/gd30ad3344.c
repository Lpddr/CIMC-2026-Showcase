/*
 * 文件作用：通过SPI3和DMA与GD30AD3344片外ADC交换16位数据。
 * 传输采用有界轮询，DMA异常时返回失败，不能把整个协议任务永久卡住。
 */
#include "gd30ad3344.h"

static uint8_t s_gd30_tx[2];
static uint8_t s_gd30_rx[2];

GD30AD3344 GD30AD3344_InitStruct;

static bool gd30_dma_transfer(uint8_t *tx, uint8_t *rx, uint16_t size)
{
    dma_single_data_parameter_struct dma_init_struct;
    uint32_t poll_count = GD30_DMA_POLL_LIMIT;
    bool transfer_ok;

    dma_deinit(GD30_DMA, GD30_DMA_CHANNEL_TX);
    dma_single_data_para_struct_init(&dma_init_struct);
    dma_init_struct.periph_addr = (uint32_t)&SPI_DATA(GD30_SPI);
    dma_init_struct.memory0_addr = (uint32_t)tx;
    dma_init_struct.direction = DMA_MEMORY_TO_PERIPH;
    dma_init_struct.periph_memory_width = DMA_PERIPH_WIDTH_8BIT;
    dma_init_struct.priority = DMA_PRIORITY_HIGH;
    dma_init_struct.number = size;
    dma_init_struct.periph_inc = DMA_PERIPH_INCREASE_DISABLE;
    dma_init_struct.memory_inc = DMA_MEMORY_INCREASE_ENABLE;
    dma_init_struct.circular_mode = DMA_CIRCULAR_MODE_DISABLE;
    dma_single_data_mode_init(GD30_DMA, GD30_DMA_CHANNEL_TX, &dma_init_struct);
    dma_channel_subperipheral_select(GD30_DMA, GD30_DMA_CHANNEL_TX, GD30_DMA_SUBPERI);

    dma_deinit(GD30_DMA, GD30_DMA_CHANNEL_RX);
    dma_init_struct.memory0_addr = (uint32_t)rx;
    dma_init_struct.direction = DMA_PERIPH_TO_MEMORY;
    dma_single_data_mode_init(GD30_DMA, GD30_DMA_CHANNEL_RX, &dma_init_struct);
    dma_channel_subperipheral_select(GD30_DMA, GD30_DMA_CHANNEL_RX, GD30_DMA_SUBPERI);

    dma_channel_enable(GD30_DMA, GD30_DMA_CHANNEL_RX);
    dma_channel_enable(GD30_DMA, GD30_DMA_CHANNEL_TX);
    spi_dma_enable(GD30_SPI, SPI_DMA_RECEIVE);
    spi_dma_enable(GD30_SPI, SPI_DMA_TRANSMIT);

    /* 正常只需很短时间；计数耗尽说明DMA没有完成，立即退出而不是死等。 */
    while ((RESET == dma_flag_get(GD30_DMA,
                                  GD30_DMA_CHANNEL_RX,
                                  DMA_FLAG_FTF)) &&
           (poll_count > 0U)) {
        poll_count--;
    }
    transfer_ok = (poll_count > 0U);

    /* 成功和失败都恢复外设状态，保证下一次通信仍有机会重新开始。 */
    spi_dma_disable(GD30_SPI, SPI_DMA_RECEIVE);
    spi_dma_disable(GD30_SPI, SPI_DMA_TRANSMIT);
    dma_channel_disable(GD30_DMA, GD30_DMA_CHANNEL_RX);
    dma_channel_disable(GD30_DMA, GD30_DMA_CHANNEL_TX);
    dma_flag_clear(GD30_DMA, GD30_DMA_CHANNEL_RX, DMA_FLAG_FTF);
    dma_flag_clear(GD30_DMA, GD30_DMA_CHANNEL_TX, DMA_FLAG_FTF);
    return transfer_ok;
}

static bool gd30_send_halfword(uint16_t half_word, uint16_t *received)
{
    bool transfer_ok;

    if (received == 0) {
        return false;
    }

    s_gd30_tx[0] = (uint8_t)(half_word >> 8);
    s_gd30_tx[1] = (uint8_t)half_word;

    GD30_CS_LOW();
    transfer_ok = gd30_dma_transfer(s_gd30_tx, s_gd30_rx, 2U);
    GD30_CS_HIGH();

    if (!transfer_ok) {
        return false;
    }

    /* 器件先发高字节，重新组合成一个16位有符号原始码。 */
    *received = (uint16_t)((uint16_t)s_gd30_rx[0] << 8U);
    *received |= (uint16_t)s_gd30_rx[1];
    return true;
}

static float gd30_pga_value(GD30AD3344_PGA_TypeDef pga)
{
    switch(pga) {
    case GD30AD3344_PGA_6V144: return 6.144f;
    case GD30AD3344_PGA_4V096: return 4.096f;
    case GD30AD3344_PGA_2V048: return 2.048f;
    case GD30AD3344_PGA_1V024: return 1.024f;
    case GD30AD3344_PGA_0V512: return 0.512f;
    case GD30AD3344_PGA_0V256: return 0.256f;
    case GD30AD3344_PGA_0V064: return 0.064f;
    default: return 2.048f;
    }
}

bool bsp_gd30ad3344_init(void)
{
    spi_parameter_struct spi_init_struct;

    rcu_periph_clock_enable(GD30_SPI_PORT_RCU);
    rcu_periph_clock_enable(GD30_CS_PORT_RCU);
    rcu_periph_clock_enable(GD30_SPI_RCU);
    rcu_periph_clock_enable(GD30_DMA_RCU);

    gpio_af_set(GD30_SPI_PORT, GD30_SPI_AF, GD30_SPI_SCK | GD30_SPI_MISO | GD30_SPI_MOSI);
    gpio_mode_set(GD30_SPI_PORT, GPIO_MODE_AF, GPIO_PUPD_NONE, GD30_SPI_SCK | GD30_SPI_MISO | GD30_SPI_MOSI);
    gpio_output_options_set(GD30_SPI_PORT, GPIO_OTYPE_PP, GPIO_OSPEED_50MHZ,
                            GD30_SPI_SCK | GD30_SPI_MISO | GD30_SPI_MOSI);

    gpio_mode_set(GD30_CS_PORT, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, GD30_CS_PIN);
    gpio_output_options_set(GD30_CS_PORT, GPIO_OTYPE_PP, GPIO_OSPEED_50MHZ, GD30_CS_PIN);
    GD30_CS_HIGH();

    spi_i2s_deinit(GD30_SPI);
    spi_init_struct.trans_mode = SPI_TRANSMODE_FULLDUPLEX;
    spi_init_struct.device_mode = SPI_MASTER;
    spi_init_struct.frame_size = SPI_FRAMESIZE_8BIT;
    spi_init_struct.clock_polarity_phase = GD30_SPIMODE;
    spi_init_struct.nss = SPI_NSS_SOFT;
    spi_init_struct.prescale = SPI_PSC_256;
    spi_init_struct.endian = SPI_ENDIAN_MSB;
    spi_init(GD30_SPI, &spi_init_struct);

    return GD30AD3344_Init();
}

bool GD30AD3344_Init(void)
{
    uint16_t discarded_data;

    GD30AD3344_InitStruct.SS = GD30AD3344_OS_DISABLE;
    GD30AD3344_InitStruct.MUX = GD30AD3344_MUX_AIN0_GND;
    GD30AD3344_InitStruct.PGA = GD30AD3344_PGA_2V048;
    GD30AD3344_InitStruct.MODE = GD30AD3344_MODE_CONTINUOUS;
    GD30AD3344_InitStruct.DR = GD30AD3344_DR_25SPS;
    GD30AD3344_InitStruct.RESERVED_1 = GD30AD3344_RESERVED_0;
    GD30AD3344_InitStruct.PULL_UP_EN = GD30AD3344_PULL_UP_DISABLE;
    GD30AD3344_InitStruct.NOP = GD30AD3344_NOP_VALID_UPDATE;
    GD30AD3344_InitStruct.RESERVED = GD30AD3344_RESERVED_1;

    spi_enable(GD30_SPI);
    /* 首次发送用于写配置，返回值属于上一轮数据，因此只检查通信是否完成。 */
    return gd30_send_halfword(GD30AD3344_InitStruct_Value, &discarded_data);
}

bool GD30AD3344_AD_Read(GD30AD3344_Channel_TypeDef ch,
                        GD30AD3344_PGA_TypeDef ref,
                        int16_t *raw,
                        float *voltage)
{
    uint16_t raw_data;

    if ((raw == 0) || (voltage == 0)) {
        return false;
    }

    GD30AD3344_InitStruct.MUX = ch;
    GD30AD3344_InitStruct.PGA = ref;
    if (!gd30_send_halfword(GD30AD3344_InitStruct_Value, &raw_data)) {
        return false;
    }

    /* 双极性16位码范围约为-32768~32767；PT100板正常使用正电压区间。 */
    *raw = (int16_t)raw_data;
    *voltage = (float)(*raw) * gd30_pga_value(ref) / 32768.0f;
    return true;
}

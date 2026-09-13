#include "bl_core.h"
#include "bl_partition.h"
#include "gd32f4xx.h"

#define BL_SRAM_START_ADDR    0x20000000UL
#define BL_SRAM_END_ADDR      0x20020000UL

typedef void (*app_entry_t)(void);

uint8_t bl_is_app1_vector_valid(void)
{
    uint32_t app_msp = *(volatile uint32_t *)BL_APP1_START_ADDR;
    uint32_t reset_handler = *(volatile uint32_t *)(BL_APP1_START_ADDR + 4UL);
    uint32_t reset_address = reset_handler & ~1UL;

    if ((app_msp == 0xFFFFFFFFUL) ||
        (app_msp < BL_SRAM_START_ADDR) ||
        (app_msp > BL_SRAM_END_ADDR) ||
        ((app_msp & 0x7UL) != 0UL)) {
        return 0U;
    }

    if ((reset_handler == 0xFFFFFFFFUL) ||
        ((reset_handler & 0x1UL) == 0UL) ||
        (reset_address < BL_APP1_START_ADDR) ||
        (reset_address > BL_APP1_END_ADDR)) {
        return 0U;
    }

    return 1U;
}

void bl_jump_to_app1(void)
{
    uint32_t index;
    uint32_t app_msp;
    uint32_t reset_handler;
    app_entry_t app_entry;

    if (bl_is_app1_vector_valid() == 0U) {
        return;
    }

    app_msp = *(volatile uint32_t *)BL_APP1_START_ADDR;
    reset_handler = *(volatile uint32_t *)(BL_APP1_START_ADDR + 4UL);
    app_entry = (app_entry_t)reset_handler;

    __disable_irq();
    SysTick->CTRL = 0U;
    SysTick->LOAD = 0U;
    SysTick->VAL = 0U;

    for (index = 0U; index < 8U; index++) {
        NVIC->ICER[index] = 0xFFFFFFFFUL;
        NVIC->ICPR[index] = 0xFFFFFFFFUL;
    }

    SCB->VTOR = BL_APP1_START_ADDR;
    __DSB();
    __ISB();
    __set_MSP(app_msp);
    __enable_irq();
    app_entry();
}

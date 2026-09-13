/*
 * 文件作用：声明Bootloader参数的加载、默认值、保存和波特率转换接口。
 */
#ifndef FUNCTION_BL_PARAM_STORE_H
#define FUNCTION_BL_PARAM_STORE_H

#include "bl_param.h"

#include <stdbool.h>
#include <stdint.h>

void bl_param_store_set_defaults(bl_param_t *param);
bool bl_param_store_load(bl_param_t *param);
bool bl_param_store_save(bl_param_t *param);
uint32_t bl_param_store_baudrate(uint32_t baud_code);

#endif /* FUNCTION_BL_PARAM_STORE_H */

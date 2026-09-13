/*
 * 文件作用：声明M15固件接收、魔术字验证和APP2暂存接口。
 */
#ifndef FUNCTION_BL_UPGRADE_H
#define FUNCTION_BL_UPGRADE_H

#include <stdbool.h>
#include <stdint.h>

bool bl_upgrade_receive_to_app2(uint32_t *app_size,
                                uint32_t *app_crc32,
                                uint32_t *error_code);
bool bl_upgrade_validate_app2(uint32_t app_size,
                              uint32_t expected_crc32,
                              uint32_t *error_code);
bool bl_upgrade_install_app2(uint32_t app_size,
                             uint32_t expected_crc32,
                             uint32_t *error_code);

#endif /* FUNCTION_BL_UPGRADE_H */

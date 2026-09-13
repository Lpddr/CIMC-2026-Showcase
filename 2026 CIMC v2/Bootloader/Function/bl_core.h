#ifndef FUNCTION_BL_CORE_H
#define FUNCTION_BL_CORE_H

#include <stdint.h>

uint8_t bl_is_app1_vector_valid(void);
void bl_jump_to_app1(void);

#endif

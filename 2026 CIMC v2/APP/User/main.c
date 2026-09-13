#include "HeaderFiles.h"
#include "bl_partition.h"

int main(void)
{
    SCB->VTOR = BL_APP1_START_ADDR;
    __DSB();
    __ISB();

    System_Init();
    UsrFunction();
}

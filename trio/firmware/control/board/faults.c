/* Any crash or unexpected interrupt: lasers off first, then reset. */
#include "board.h"

/* board.cmake makes the start-up code's Default_Handler jump here too. */
void __attribute__((noreturn)) crash(void);
void crash(void)
{
    laser_enable(false);
    NVIC_SystemReset();
}
void HardFault_Handler(void) { crash(); }
void MemManage_Handler(void) { crash(); }
void BusFault_Handler(void) { crash(); }
void UsageFault_Handler(void) { crash(); }
void NMI_Handler(void)
{
    if (!board_flash_error())
        crash();
}

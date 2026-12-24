/* Any crash or unexpected interrupt: start again. The lasers belong to the
 * other processor, which switches them off when this one stops answering. */
#include "board.h"

/* board.cmake makes the start-up code's Default_Handler jump here too. */
void __attribute__((noreturn)) crash(void);
void crash(void) { NVIC_SystemReset(); }
void HardFault_Handler(void) { crash(); }

/* The counting processor of Trio's main board r4 */
#include "board.h"
#include "counter.h"

#define AGAIN_MS 2000u         /* try converters that don't answer again so often */

int main(void)
{
    SCB_EnableICache();
    SCB_EnableDCache();
    HAL_Init();
    NVIC_SetPriority(SysTick_IRQn, URGENT_TICK);
    clocks_start();
    watchdog_start();
    board_start();
    lines_start();
    usb_start();
    counter_init();
    bool running = converters_start();
    uint32_t tried = HAL_GetTick();
    for (;;) {
        if (running && converters_fault()) {
            converters_stop();
            running = false;
            tried = HAL_GetTick() - AGAIN_MS; /* at once */
        }
        if (!running && HAL_GetTick() - tried >= AGAIN_MS) {
            counter_restart();
            running = converters_start();
            tried = HAL_GetTick();
        }
        counter_poll();        /* looks at USB and the serial lines too */
        watchdog_feed();
    }
}

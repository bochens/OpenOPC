/* The program of Trio's control processor. */
#include "board.h"
#include "control.h"
#include "pins.h"

static volatile bool cover_fell;

static void lasers_dark(void)
{
    laser_enable(false);
    for (int k = 0; k < LASERS; k++)
        laser_set(k, 0);
}

/* COVER_OK dropped. The hardware has cut the lasers already; this makes sure
 * that closing the cover does not bring them back. */
void EXTI9_5_IRQHandler(void)
{
    lasers_dark();
    EXTI->PR1 = 1u << PIN_COVER_OK;
    cover_fell = true;
    control_cover_interrupt();
}

void TIM7_DAC_IRQHandler(void)
{
    lasers_in_t in;
    lasers_out_t out;
    TIM7->SR = 0;
    board_ticks++;
    cover_fell = false;
    board_read_lasers(&in);
    control_ms(&in, &out);
    uint32_t key = board_lock();
    if (cover_fell) { /* it dropped meanwhile */
        lasers_dark();
    } else {
        for (int k = 0; k < LASERS; k++)
            laser_set(k, out.set_v[k]);
        laser_enable(out.enable);
    }
    board_unlock(key);
    fan_interrupt_again();
}

/* Fed only while both the main loop and the lasers' timer run. */
static void feed(void)
{
    static uint32_t fed;
    if (board_ticks != fed) {
        fed = board_ticks;
        watchdog_feed();
    }
}

int main(void)
{
    watchdog_start();
    board_init();
    delay_us(30000); /* the flow sensor needs 25 ms after power-up */
    i2c_start();
    uart_start();
    control_init();
    cover_interrupt_start();
    fan_interrupt_start();
    ms_timer_start();
    for (;;) {
        for (int b, n = 0; n < 256 && (b = uart_byte()) >= 0; n++)
            control_byte((uint8_t)b);
        control_poll();
        uart_poll();
        feed();
    }
}

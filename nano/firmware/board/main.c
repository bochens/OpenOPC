/* The firmware for OpenOPC Nano. */
#include "board.h"
#include "instrument.h"
#include "pins.h"

static volatile bool cover_fell;

/* COVER_OK dropped: the lid or the host's loop opened. The hardware has cut the
 * laser already; this makes sure that closing it does not bring it back. */
void EXTI9_5_IRQHandler(void)
{
    board_laser_kill();
    EXTI->PR1 = 1u << PIN_COVER_OK;
    cover_fell = true;
    instrument_cover_interrupt();
}

void EXTI15_10_IRQHandler(void) { fan_pulse_interrupt(); }

void TIM7_IRQHandler(void)
{
    static laser_out_t out;
    laser_in_t in;
    TIM7->SR = 0;
    board_ticks++;
    cover_fell = false;
    board_read_laser(&in, out.want_lid);
    instrument_ms(&in, &out);
    uint32_t key = board_lock();
    if (cover_fell) { /* it dropped meanwhile */
        board_laser_kill();
    } else {
        laser_line(out.line);
        laser_set(out.set_connected, out.set_v);
    }
    board_unlock(key);
}

/* Half of the sample buffer is full, 0.512 ms after the last time. */
void DMA1_Channel1_IRQHandler(void)
{
    uint32_t f = DMA1->ISR;
    DMA1->IFCR = DMA_IFCR_CGIF1;
    if (f & DMA_ISR_HTIF1)
        instrument_samples(dma_hi, dma_lo);
    if (f & DMA_ISR_TCIF1)
        instrument_samples(dma_hi + BLOCK, dma_lo + BLOCK);
}

int main(void)
{
    watchdog_start();
    board_init();
    instrument_init();
    serial_start();
    sampling_start();
    pin_interrupts_start();
    ms_timer_start();
    uint32_t fed = 0;
    for (;;) {
        int port;
        serial_poll();
        char *line = serial_line(&port);
        if (line)
            instrument_command(line, port);
        instrument_poll();
        /* Fed only while both this loop and the laser's timer run. */
        if (board_ticks != fed) {
            fed = board_ticks;
            watchdog_feed();
        }
    }
}

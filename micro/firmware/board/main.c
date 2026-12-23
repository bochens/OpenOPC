/* The firmware for OpenOPC Micro. */
#include "board.h"
#include "instrument.h"
#include "pins.h"
#include "sdcard.h"

static volatile bool cover_fell;

/* COVER_OK dropped: a switch or the host's loop opened. The hardware has cut
 * the laser already; this makes sure that closing it does not bring it back. */
void EXTI9_5_IRQHandler(void)
{
    laser_set(false, 0);
    bool loop = board_loop_fell();
    board_laser_kill();
    EXTI->PR1 = 1u << PIN_COVER_OK;
    cover_fell = true;
    instrument_cover_interrupt(loop);
}

void TIM7_DAC_IRQHandler(void)
{
    laser_in_t in;
    laser_out_t out;
    TIM7->SR = 0;
    board_ticks++;
    cover_fell = false;
    board_read_laser(&in);
    instrument_ms(&in, &out);
    uint32_t key = board_lock();
    if (cover_fell) { /* it dropped meanwhile */
        board_laser_kill();
    } else {
        laser_set(out.set_connected, out.set_v);
        laser_enable(out.enable);
    }
    board_unlock(key);
}

/* Half of the sample buffer is full, 1.024 ms after the last time. */
void DMA1_Channel1_IRQHandler(void)
{
    uint32_t f = DMA1->ISR;
    DMA1->IFCR = DMA_IFCR_CGIF1;
    if (f & DMA_ISR_HTIF1)
        instrument_samples(dma_hi, dma_lo, dma_big);
    if (f & DMA_ISR_TCIF1)
        instrument_samples(dma_hi + BLOCK, dma_lo + BLOCK, dma_big + BLOCK);
}

/* Fed only while both the main loop and the laser's timer run. */
static void feed(void)
{
    static uint32_t fed;
    if (board_ticks != fed) {
        fed = board_ticks;
        watchdog_feed();
    }
}

/* The memory card is busy. One wait takes half a second at most, but writing
 * can need many of them, a few seconds together with a slow card. Each has its
 * own time limit, so feeding the watchdog here can't hide an endless loop. The
 * cover switches and the laser's checks run in interrupts and don't wait. Nor
 * does a stop command. */
void card_wait(void)
{
    serial_poll();
    if (instrument_busy_room()) {
        int port;
        char *line = serial_line(&port);
        if (line)
            instrument_busy_command(line, port);
    }
    instrument_drain();
    feed();
}

int main(void)
{
    watchdog_start();
    board_init();
    i2c_start();
    instrument_init();
    serial_start();
    sampling_start();
    cover_interrupt_start();
    ms_timer_start();
    for (;;) {
        int port;
        serial_poll();
        char *line = serial_line(&port);
        if (line)
            instrument_command(line, port);
        instrument_poll();
        feed();
    }
}

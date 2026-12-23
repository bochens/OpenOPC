/* The firmware for main board r4. */
#include "board.h"
#include "instrument.h"
#include "pins.h"

static volatile bool cover_fell;

/* COVER_OK dropped. The hardware has cut the laser already; this makes sure
 * that closing the cover does not bring it back. */
void EXTI9_5_IRQHandler(void)
{
    laser_enable(false);
    EXTI->PR1 = 1u << PIN_COVER_OK;
    cover_fell = true;
    instrument_cover_interrupt();
}

void TIM7_DAC_IRQHandler(void)
{
    TIM7->SR = 0;
    board_ticks++;
    cover_fell = false;
    slow_t slow = board_read_slow();
    laser_in_t in = {
        .cover_ok = cover_ok(),
        .cover_mid = cover_mid(),
        .current_ma = slow.current_ma,
        .temp_ratio = slow.temp_ratio,
        .monitor_v = slow.monitor_v,
    };
    laser_out_t out;
    instrument_ms(&in, &out);
    laser_set(out.set_connected, out.set_v);
    uint32_t key = board_lock();
    laser_enable(out.enable && !cover_fell); /* it may have dropped meanwhile */
    board_unlock(key);
}

/* Half of the sample buffer is full, 1.024 ms after the last time. TRIG_OUT is
 * high while this works: a scope there shows how busy the processor is. */
void DMA1_Channel1_IRQHandler(void)
{
    uint32_t f = DMA1->ISR;
    DMA1->IFCR = DMA_IFCR_CGIF1;
    GPIOB->BSRR = 1u << PIN_TRIG_OUT;
    if (f & DMA_ISR_HTIF1)
        instrument_samples(dma_hi, dma_lo);
    if (f & DMA_ISR_TCIF1)
        instrument_samples(dma_hi + BLOCK, dma_lo + BLOCK);
    GPIOB->BSRR = 1u << (PIN_TRIG_OUT + 16);
}

int main(void)
{
    watchdog_start();
    board_init();
    delay_us(30000); /* the flow sensor needs 25 ms after power-up */
    i2c_start();
    instrument_init();
    usb_start();
    sampling_start();
    cover_interrupt_start();
    ms_timer_start();
    uint32_t fed = 0;
    for (;;) {
        usb_poll();
        char *line = usb_line();
        if (line)
            instrument_command(line);
        instrument_poll();
        /* Fed only while both this loop and the laser's timer run. */
        if (board_ticks != fed) {
            fed = board_ticks;
            watchdog_feed();
        }
    }
}

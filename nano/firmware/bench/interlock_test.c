/* ONLY WITH A 100 OHM, 1/4 W RESISTOR IN PLACE OF THE LASER, never with the
 * laser. This is a bench test for the lid switches and the host's loop, not
 * the instrument's firmware.
 *
 * It does what a broken program might do: it asks for the highest laser
 * current and drives the pins COVER_OK, COVER_MID and COVER_MID2 high, although
 * they are inputs. The hardware must still keep the current near zero while a
 * switch or the loop is open. See "Tests for builders" in nano/README.md.
 *
 * It stops if the laser's own photodiode gives a signal, but that is a last
 * resort: check for yourself that no laser is fitted. Load the normal firmware
 * when the test is done.
 *
 * Lamp: blinking = waiting 5 s. Steady = driving. Off = stopped, because light
 * was seen or 10 minutes are over. Take the power away to run it again.
 */
#include "board.h"
#include "pins.h"
#include <math.h>

static void drive(GPIO_TypeDef *g, int pin, bool on)
{
    g->BSRR = 1u << pin;
    g->MODER = (g->MODER & ~(3u << (2 * pin))) | (on ? 1u : 0u) << (2 * pin);
}

static void drive_all(bool on)
{
    drive(GPIOA, PIN_COVER_OK, on);
    drive(GPIOB, PIN_COVER_MID, on);
    drive(GPIOB, PIN_COVER_MID2, on);
}

static void stop(void)
{
    laser_line(LINE_LOW);
    laser_set(false, 0);
    drive_all(false);
    board_light(false);
    for (;;) {
        delay_us(1000);
        watchdog_feed();
    }
}

/* With no laser fitted, a resistor holds PWR_MON at 0 V. */
static void check_no_laser(void)
{
    static int bad;
    laser_in_t in;
    board_read_laser(&in, false);
    bad = in.monitor_v < 0.1f ? 0 : bad + 1; /* no reading counts as bad */
    if (bad > 2)
        stop();
}

int main(void)
{
    watchdog_start();
    board_init();
    for (int ms = 0; ms < 5000; ms++) {
        board_light(ms / 250 % 2);
        check_no_laser();
        delay_us(1000);
        watchdog_feed();
    }
    board_light(true);
    for (int ms = 0; ms < 600000; ms++) {
        check_no_laser();
        drive_all(true);
        laser_set(true, 3.3f);
        laser_line(LINE_HIGH);
        delay_us(1000);
        watchdog_feed();
    }
    stop();
}

/* ONLY WITH A 47 OHM, 1/4 W RESISTOR IN PLACE OF THE LASER, never with the
 * laser. This is a bench test for the three switches and the host's loop, not
 * the instrument's firmware.
 *
 * It does what a broken program might do: it asks for the highest laser
 * current and drives the pins COVER_OK, COVER_MID and LOOP_OK high, although
 * they are inputs. The hardware must still keep the current near zero while a
 * switch or the loop is open. Test each of the four by itself.
 *
 * It stops if it sees the laser holder's thermistor on J6, but that is a last
 * resort: check for yourself that no laser is fitted. Load the normal firmware
 * when the test is done.
 *
 * Lamp: blinking = waiting 5 s. Steady = driving. Off = stopped, because a
 * thermistor was seen or 10 minutes are over. Take the power away to run it
 * again.
 */
#include "board.h"
#include "instrument.h"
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
    drive(GPIOB, PIN_LOOP_OK, on);
}

static void stop(void)
{
    board_laser_kill();
    drive_all(false);
    board_light(false);
    for (;;) {
        delay_us(1000);
        watchdog_feed();
    }
}

/* With nothing on the thermistor's pins, a resistor pulls LASER_TEMP up. */
static void check_no_laser(void)
{
    static int bad;
    laser_in_t in;
    board_read_laser(&in);
    bad = in.temp_ratio > 0.97f ? 0 : bad + 1; /* no reading counts as bad */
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
        laser_enable(true);
        delay_us(1000);
        watchdog_feed();
    }
    stop();
}

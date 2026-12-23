/* Bench test for the cover switches. NOT the instrument's program.
 *
 * It does what a broken program might do: it asks for full current in all
 * three lasers and drives COVER_OK and COVER_MID high, although they are
 * inputs. The hardware must still keep all currents at zero while any switch
 * is open.
 *
 * Only with a 10 ohm resistor of 2 W or more in place of each laser. It stops
 * if it sees the temperature sensor of a laser, but that is a last resort:
 * check the cables yourself. Load the normal program when the test is done.
 *
 * Yellow and blue blinking in turn = waiting 5 s. Blue = driving, and COVER_OK
 * reads high. Blue blinking fast = driving, and COVER_OK reads low. Yellow =
 * stopped: a temperature sensor is connected, or 10 minutes are over. Press
 * RESET to run again.
 */
#include "board.h"
#include "pins.h"

static void drive(GPIO_TypeDef *g, int pin, bool on)
{
    g->BSRR = 1u << pin;
    g->MODER = (g->MODER & ~(3u << (2 * pin))) | (on ? 1u : 0u) << (2 * pin);
}

static void stop(void)
{
    laser_enable(false);
    for (int k = 0; k < LASERS; k++)
        laser_set(k, 0);
    drive(GPIOA, PIN_COVER_OK, false);
    drive(GPIOB, PIN_COVER_MID, false);
    board_blue(false);
    board_yellow(true);
    for (;;) {
        delay_us(1000);
        watchdog_feed();
    }
}

/* Anything but an open circuit means that something is plugged in there. */
static void check_no_laser(void)
{
    static int bad;
    lasers_in_t in;
    board_read_lasers(&in);
    bool open = true;
    for (int k = 0; k < LASERS; k++)
        open = open && in.temp_ratio[k] > 0.97f;
    bad = open ? 0 : bad + 1;
    if (bad > 2)
        stop();
}

int main(void)
{
    watchdog_start();
    board_init();
    for (int ms = 0; ms < 5000; ms++) {
        board_yellow(ms / 250 % 2);
        board_blue(!(ms / 250 % 2));
        check_no_laser();
        delay_us(1000);
        watchdog_feed();
    }
    board_yellow(false);
    for (int ms = 0; ms < 600000; ms++) {
        check_no_laser();
        drive(GPIOA, PIN_COVER_OK, false); /* let go for a look */
        delay_us(50);
        board_blue(cover_ok() || ms / 60 % 2);
        drive(GPIOA, PIN_COVER_OK, true);
        drive(GPIOB, PIN_COVER_MID, true);
        for (int k = 0; k < LASERS; k++)
            laser_set(k, 3.3f);
        laser_enable(true);
        delay_us(900);
        watchdog_feed();
    }
    stop();
}

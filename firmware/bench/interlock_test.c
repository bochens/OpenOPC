/* Bench test for the cover switches. NOT the instrument's firmware.
 *
 * It does what a broken program might do: it asks for full laser current and
 * drives COVER_OK and COVER_MID high, although they are inputs. The hardware
 * must still keep the current at zero while any switch is open. See "Test the
 * switches without a laser" in the assembly and laser safety guide.
 *
 * Only with a 10 ohm, 1 W resistor in place of the laser. It stops if it sees
 * the laser's temperature sensor on J6, but that is a last resort: check the
 * cable yourself. Load the normal firmware when the test is done.
 *
 * LEDs: yellow and blue blinking in turn = waiting 5 s. Blue = driving.
 * Yellow = stopped: a temperature sensor is connected, or 10 minutes are over.
 * Press RESET to run again.
 */
#include "board.h"
#include "pins.h"
#include "sensors.h"
#include <math.h>

static void drive(GPIO_TypeDef *g, int pin, bool on)
{
    g->BSRR = 1u << pin;
    g->MODER = (g->MODER & ~(3u << (2 * pin))) | (on ? 1u : 0u) << (2 * pin);
}

static void lights(bool yellow, bool blue)
{
    GPIOB->BSRR = 1u << (PIN_LED_A + (yellow ? 0 : 16)) | 1u << (PIN_LED_B + (blue ? 0 : 16));
}

static void stop(void)
{
    laser_enable(false);
    laser_set(false, 0);
    drive(GPIOA, PIN_COVER_OK, false);
    drive(GPIOB, PIN_COVER_MID, false);
    lights(true, false);
    for (;;) {
        delay_us(1000);
        watchdog_feed();
    }
}

/* Anything but an open circuit means that something is plugged in there. */
static void check_no_laser(void)
{
    static int bad;
    bad = board_read_slow().temp_ratio > 0.97f ? 0 : bad + 1;
    if (bad > 2)
        stop();
}

int main(void)
{
    watchdog_start();
    board_init();
    for (int ms = 0; ms < 5000; ms++) {
        lights(ms / 250 % 2, !(ms / 250 % 2));
        check_no_laser();
        delay_us(1000);
        watchdog_feed();
    }
    lights(false, true);
    for (int ms = 0; ms < 600000; ms++) {
        check_no_laser();
        drive(GPIOA, PIN_COVER_OK, true);
        drive(GPIOB, PIN_COVER_MID, true);
        laser_set(true, 3.3f);
        laser_enable(true);
        delay_us(1000);
        watchdog_feed();
    }
    stop();
}

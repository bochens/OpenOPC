#include "outside.h"
#include "sensors.h"
#include "wires.h"
#include <stddef.h>

#define ADDRESS 0x44
/* The most exact reading of each sensor, ready after 16 and 9 ms, without the
 * heater. Never send 0x24 to look for an SHT3x: it starts one of its readings,
 * but in an SHT4x it switches on the heater. */
static const uint8_t measure_sht3x[] = {0x2C, 0x06}, measure_sht4x[] = {0xFD};

static bool asked, sht3x = true;

static bool fetch(uint8_t raw[6]) { return wires_transfer(ADDRESS, NULL, 0, raw, 6); }

static bool ask(void)
{
    return sht3x ? wires_transfer(ADDRESS, measure_sht3x, sizeof measure_sht3x, NULL, 0)
                 : wires_transfer(ADDRESS, measure_sht4x, sizeof measure_sht4x, NULL, 0);
}

bool outside_read(float *temp_c, float *humidity)
{
    uint8_t raw[6];
    bool ok = asked && fetch(raw) && sht_parse(raw, sht3x, temp_c, humidity);
    if (!ok) {
        /* A reading left in the sensor must not be taken for one of the other
         * kind. Reading it deletes it. */
        fetch(raw);
        if (asked) /* it took the command but gave no reading: the other kind? */
            sht3x = !sht3x;
    }
    asked = ask();
    if (!asked) {
        sht3x = !sht3x;
        asked = ask();
    }
    return ok;
}

#include "outside.h"
#include "sensors.h"

#define ADDRESS 0x44
/* The most exact reading of each sensor, ready after 16 and 9 ms, without the
 * heater. Never send 0x24 to look for an SHT3x: it starts one of its readings,
 * but in an SHT4x it switches on the heater. */
static const uint8_t measure_sht3x[] = {0x2C, 0x06}, measure_sht4x[] = {0xFD};

static bool asked, sht3x = true;

static void wire(wire_t w, bool high)
{
    board_wire(w, high);
    board_wire_wait();
}

/* One bit each way: ours is `out`, high to listen */
static bool bit(bool out)
{
    wire(WIRE_DATA, out);
    wire(WIRE_CLOCK, true);
    bool in = board_wire_high(WIRE_DATA);
    wire(WIRE_CLOCK, false);
    return in;
}

static uint8_t byte(uint8_t out, bool last_bit, bool *answer)
{
    uint8_t in = 0;
    for (int i = 7; i >= 0; i--)
        in = (uint8_t)(in << 1 | bit(out >> i & 1));
    *answer = !bit(last_bit); /* the other side pulls the wire low: "got it" */
    return in;
}

/* False if a wire is stuck or shorted */
static bool begin(void)
{
    /* A sensor that was cut off halfway may hold the data wire. Nine clocks free it. */
    wire(WIRE_DATA, true);
    wire(WIRE_CLOCK, true);
    for (int i = 0; i < 9 && !board_wire_high(WIRE_DATA); i++) {
        wire(WIRE_CLOCK, false);
        wire(WIRE_CLOCK, true);
    }
    if (!board_wire_high(WIRE_DATA) || !board_wire_high(WIRE_CLOCK))
        return false;
    wire(WIRE_DATA, false);
    if (board_wire_high(WIRE_DATA)) /* held high */
        return false;
    wire(WIRE_CLOCK, false);
    return true;
}

static void end(void)
{
    wire(WIRE_DATA, false);
    wire(WIRE_CLOCK, true);
    wire(WIRE_DATA, true);
}

static bool fetch(uint8_t raw[6])
{
    bool ok, there;
    if (!begin())
        return false;
    byte(ADDRESS << 1 | 1, true, &there);
    for (int i = 0; i < 6 && there; i++)
        raw[i] = byte(0xFF, i == 5, &ok);
    end();
    return there;
}

static bool ask(void)
{
    const uint8_t *command = sht3x ? measure_sht3x : measure_sht4x;
    int n = sht3x ? sizeof measure_sht3x : sizeof measure_sht4x;
    bool there, taken;
    if (!begin())
        return false;
    byte(ADDRESS << 1, true, &there);
    taken = there;
    for (int i = 0; i < n && taken; i++)
        byte(command[i], true, &taken);
    end();
    return taken;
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

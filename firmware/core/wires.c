#include "wires.h"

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

/* The address, with the direction in the lowest bit */
static bool call(uint8_t addr, bool reading)
{
    bool there;
    byte((uint8_t)(addr << 1 | reading), true, &there);
    return there;
}

bool wires_transfer(uint8_t addr, const uint8_t *out, int n_out, uint8_t *in, int n_in)
{
    bool ok = true, ignored;
    if (n_out) {
        if (!begin())
            return false;
        ok = call(addr, false);
        for (int i = 0; i < n_out && ok; i++)
            byte(out[i], true, &ok);
    }
    if (n_in && ok) {
        if (!begin()) /* after a write, this starts again without letting go */
            return false;
        ok = call(addr, true);
        for (int i = 0; i < n_in && ok; i++)
            in[i] = byte(0xFF, i == n_in - 1, &ignored);
    }
    end();
    return ok;
}

#include "sim_wire.h"
#include "outside.h"
#include <math.h>
#include <stdint.h>
#include <string.h>

sim_wire_t sim_wire;
static int cut = -1;

void sim_wire_cut(int bits) { cut = bits; }

static struct {
    bool clock, data;          /* what the processor does with the wires */
    bool pull;                 /* the sensor pulls the data wire low */
    enum { IDLE, ADDRESS, COMMAND, SENDING } state;
    int n;                     /* bits of this byte, 8 = the answer bit */
    int at;                    /* byte being sent */
    unsigned in, command;      /* the byte coming in, and the one before it */
    bool measured;
    uint8_t raw[6];
} w;

void sim_wire_reset(void)
{
    memset(&w, 0, sizeof w);
    w.clock = w.data = true;
    cut = -1;
    sim_wire = (sim_wire_t){.fitted = true, .temp_c = 25, .humidity = 40};
}

bool sim_wire_level(wire_t x)
{
    return x == WIRE_CLOCK ? w.clock && !sim_wire.clock_shorted
                           : w.data && !(w.pull && sim_wire.fitted) && !sim_wire.data_shorted;
}

/* Sensirion's checksum over two bytes: polynomial 0x31, start 0xFF */
static uint8_t crc8(const uint8_t *b)
{
    unsigned c = 0xFF00u ^ (unsigned)(b[0] << 8 | b[1]);
    for (int i = 0; i < 16; i++)
        c = (c & 0x8000 ? c << 1 ^ 0x3100 : c << 1) & 0xFFFF;
    return (uint8_t)(c >> 8);
}

static void measure(void)
{
    unsigned t = (unsigned)lroundf((sim_wire.temp_c + 45) / 175 * 65535);
    unsigned h = (unsigned)lroundf((sim_wire.sht4x ? (sim_wire.humidity + 6) / 125 : sim_wire.humidity / 100) * 65535);
    w.raw[0] = (uint8_t)(t >> 8), w.raw[1] = (uint8_t)t, w.raw[2] = crc8(w.raw);
    w.raw[3] = (uint8_t)(h >> 8), w.raw[4] = (uint8_t)h, w.raw[5] = crc8(w.raw + 3);
    w.raw[5] ^= sim_wire.wrong_sum;
    w.measured = true;
}

/* The sensor changes the data wire while the clock is low. */
static void clock_falls(void)
{
    if (w.state == IDLE)
        return;
    if (w.state == SENDING && w.n < 8) {
        w.pull = !(w.raw[w.at] >> (7 - w.n) & 1);
        return;
    }
    w.pull = false;
    if (w.n < 8 || w.state == SENDING)
        return;
    /* a byte came in */
    if (w.state == ADDRESS && sim_wire.deaf > 0)
        sim_wire.deaf--;
    else if (w.state == ADDRESS)
        w.pull = w.in == 0x88 || (w.in == 0x89 && w.measured);
    else if (sim_wire.sht4x)
        w.pull = w.in == 0xFD;
    else /* takes the first byte of any command, and the second if it knows both */
        w.pull = w.at == 0 || (w.command == 0x2C && w.in == 0x06);
    if (w.state == COMMAND && sim_wire.sht4x)
        sim_wire.heated |= w.in == 0x39 || w.in == 0x32 || w.in == 0x2F || w.in == 0x24 || w.in == 0x1E || w.in == 0x15;
}

static void clock_rises(void)
{
    sim_wire.bits++;
    if (cut >= 0 && cut-- == 0)
        sim_wire.fitted = false;
    if (w.state == IDLE)
        return;
    bool data = sim_wire_level(WIRE_DATA);
    if (w.n < 8) {
        w.in = (w.in << 1 | data) & 255;
        w.n++;
        return;
    }
    w.n = 0;                   /* that was the answer bit */
    if (w.state == ADDRESS && w.pull) {
        w.state = w.in & 1 ? SENDING : COMMAND;
        w.at = 0;
    } else if (w.state == COMMAND && w.pull && !sim_wire.sht4x && w.at == 0) {
        w.command = w.in;
        w.at = 1;
    } else if (w.state == COMMAND && w.pull) {
        measure();
        w.state = IDLE;
    } else if (w.state == SENDING && !data && w.at < 5) {
        w.at++;
    } else {
        sim_wire.readings += w.state == SENDING && w.at == 5;
        if (w.state == SENDING)
            w.measured = false;
        w.state = IDLE;
    }
}

void sim_wire_set(wire_t x, bool high)
{
    if (x == WIRE_DATA) {
        if (w.clock && w.data != high) { /* a start, or a stop */
            w.state = high ? IDLE : ADDRESS;
            w.n = 0;
            w.pull = false;
        }
        w.data = high;
    } else if (w.clock != high) {
        w.clock = high;
        if (high)
            clock_rises();
        else
            clock_falls();
    }
}

#ifndef SIM_WIRE_ONLY /* Trio has two such pairs of wires and picks one itself */
void board_wire(wire_t x, bool high) { sim_wire_set(x, high); }
bool board_wire_high(wire_t x) { return sim_wire_level(x); }
void board_wire_wait(void) {}
#endif

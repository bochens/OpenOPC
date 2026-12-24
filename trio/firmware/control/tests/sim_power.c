#include "sim_power.h"
#include <math.h>
#include <string.h>

charger_t charger;
static uint8_t reg[256];

static struct {
    bool clock, data, pull, reading;
    enum { IDLE, ADDRESS, POINTER, WRITING, SENDING } state;
    int n;
    unsigned in;
    uint8_t at;
} w;

static void defaults(void)
{
    reg[0x0F] = 0xA2;
    reg[0x10] = 0x85;
    reg[0x14] = 0x16;
    reg[0x2E] = 0x30;
    charger.watchdog_ms = 0;
}

void charger_reset(void)
{
    memset(&w, 0, sizeof w);
    memset(reg, 0, sizeof reg);
    w.clock = w.data = true;
    charger = (charger_t){.fitted = true, .external = true, .volts = 15.6f, .amps = 1};
    defaults();
}

void charger_ms(void)
{
    if (++charger.watchdog_ms > 40000)
        defaults();
}

bool charger_may(void) { return reg[0x0F] & 0x20; }

static void number(uint8_t at, float x)
{
    int16_t v = (int16_t)lroundf(x * 1000);
    reg[at] = (uint8_t)((uint16_t)v >> 8);
    reg[at + 1] = (uint8_t)v;
}

static void measure(void)
{
    reg[0x1B] = charger.external ? 0x0B : 0;
    reg[0x1C] = charger.external && charger.amps > 0 && charger_may() ? 3 << 5 : 0;
    if (!(reg[0x2E] & 0x80))
        return;
    number(0x3B, charger.volts);
    number(0x33, charger.external || reg[0x14] & 0x20 ? charger.amps : 0);
}

static void take(uint8_t v)
{
    if (w.at == 0x10 && v & 8) {
        charger.watchdog_ms = 0;
        v &= 0xF7;
    }
    uint8_t may = w.at == 0x14 || w.at == 0x0F ? 0x20 : w.at == 0x2E ? 0xFF : 0;
    charger.others += ((reg[w.at] ^ v) & ~may & 0xFF) != 0;
    reg[w.at++] = v;
}

bool charger_level(wire_t x) { return x == WIRE_CLOCK ? w.clock : w.data && !(w.pull && charger.fitted); }

static void falls(void)
{
    if (w.state == SENDING && w.n < 8) {
        w.pull = !(reg[w.at] >> (7 - w.n) & 1);
        return;
    }
    w.pull = w.n == 8 && (w.state == POINTER || w.state == WRITING || (w.state == ADDRESS && w.in >> 1 == 0x6B));
}

static void rises(void)
{
    if (w.state == IDLE)
        return;
    bool data = charger_level(WIRE_DATA);
    if (w.n < 8) {
        w.in = (w.in << 1 | data) & 255;
        w.n++;
        return;
    }
    w.n = 0;
    if (data) { /* nobody took it, or the reader has enough */
        w.state = IDLE;
    } else if (w.state == ADDRESS) {
        w.state = w.in & 1 ? SENDING : POINTER;
        measure();
    } else if (w.state == POINTER) {
        w.at = (uint8_t)w.in;
        w.state = WRITING;
    } else if (w.state == WRITING) {
        take((uint8_t)w.in);
    } else {
        w.at++;
    }
}

void charger_wire(wire_t x, bool high)
{
    if (x == WIRE_DATA) {
        if (w.clock && w.data != high) {
            w.state = high ? IDLE : ADDRESS;
            w.n = 0;
            w.pull = false;
        }
        w.data = high;
    } else if (w.clock != high) {
        w.clock = high;
        if (high)
            rises();
        else
            falls();
    }
}

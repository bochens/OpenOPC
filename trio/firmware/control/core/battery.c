#include "battery.h"
#include "wires.h"
#include <math.h>
#include <stddef.h>
#include <string.h>

/* Registers of the BQ25798. Two-byte numbers come high byte first. */
#define R_CONTROL_0 0x0F          /* bit 5: may charge */
#define R_CONTROL_1 0x10          /* bit 3: resets its watchdog */
#define R_CONTROL_5 0x14          /* bit 5: also measure the current out of the battery */
#define R_STATUS_0 0x1B           /* bit 3: the supply is good. Then R_STATUS_1, bits 7 to 5: charging */
#define R_ADC_CONTROL 0x2E
#define R_IBAT 0x33               /* 1 mA, signed */
#define R_VBAT 0x3B               /* 1 mV */
#define ADC_ON 0x80               /* all the time, 15 bits */

#define CELLS 4
#define PACK_OHM 0.12f            /* estimated for the pack, its fuse and its wires */
#define SMOOTH_S 30.0f

void battery_init(battery_t *b)
{
    memset(b, 0, sizeof *b);
    b->volts = b->amps = b->percent = b->minutes = b->watts = NAN;
}

/* A common lithium cell with a graphite electrode, at rest */
float battery_charge(float v)
{
    static const float table[][2] = {{3.0f, 0}, {3.3f, 4}, {3.45f, 9}, {3.55f, 18}, {3.65f, 35}, {3.75f, 51}, {3.85f, 63},
                                     {3.95f, 75}, {4.05f, 86}, {4.18f, 100}};
    enum { N = sizeof table / sizeof *table };
    if (!(v > table[0][0]))
        return 0;
    for (int i = 1; i < N; i++)
        if (v < table[i][0])
            return table[i - 1][1] + (v - table[i - 1][0]) / (table[i][0] - table[i - 1][0]) * (table[i][1] - table[i - 1][1]);
    return 100;
}

static bool get(uint8_t reg, uint8_t *to, int n) { return wires_transfer(CHARGER_ADDR, &reg, 1, to, n); }
static bool put(uint8_t reg, uint8_t v) { return wires_transfer(CHARGER_ADDR, (const uint8_t[]){reg, v}, 2, NULL, 0); }

/* The charger forgets both settings when its watchdog runs out after 40 s, and
 * then charges with the values that its resistors set. The only thing changed
 * here is whether it charges at all. */
static bool keep_measuring(bool may_charge)
{
    uint8_t c0, c1, c5, adc;
    if (!get(R_CONTROL_0, &c0, 1) || (!(c0 & 0x20) == may_charge && !put(R_CONTROL_0, c0 ^ 0x20)))
        return false;
    if (!get(R_CONTROL_1, &c1, 1) || !get(R_CONTROL_5, &c5, 1) || !get(R_ADC_CONTROL, &adc, 1))
        return false;
    bool on = adc == ADC_ON && c5 & 0x20;
    bool ok = put(R_CONTROL_1, c1 | 8);
    if (!(c5 & 0x20))
        ok = ok && put(R_CONTROL_5, c5 | 0x20);
    if (adc != ADC_ON)
        ok = ok && put(R_ADC_CONTROL, ADC_ON);
    return ok && on; /* just switched on: no readings yet */
}

static void smooth(float *x, float to, float dt)
{
    *x = isnan(*x) ? to : *x + (to - *x) * fminf(1, dt / SMOOTH_S);
}

void battery_poll(battery_t *b, bool may_charge, float dt)
{
    uint8_t s[2], i[2], v[2];
    float volts = 0;
    bool ok = keep_measuring(may_charge) && get(R_STATUS_0, s, 2) && get(R_IBAT, i, 2) && get(R_VBAT, v, 2);
    if (ok) {
        volts = (float)(v[0] << 8 | v[1]) / 1000;
        ok = volts > 8 && volts < 18;
    }
    if (!ok) {
        if (++b->silent >= 3)
            battery_init(b);
        return;
    }
    b->silent = 0;
    b->volts = volts;
    b->amps = (float)(int16_t)(i[0] << 8 | i[1]) / 1000;
    bool external = s[0] >> 3 & 1;
    if (external != b->external)
        b->watts = NAN;
    b->external = external;
    int charge = s[1] >> 5;
    b->charging = external && charge >= 1 && charge <= 6;
    smooth(&b->percent, battery_charge((volts - b->amps * PACK_OHM) / CELLS), dt);
    smooth(&b->watts, -volts * b->amps, dt);
    float stop = battery_charge(BATTERY_EMPTY_V / CELLS + 0.05f);
    b->minutes = !external && b->watts > 1 ? fmaxf(0, b->percent - stop) / 100 * BATTERY_WH / b->watts * 60 : NAN;
    b->empty_s = !external && volts < BATTERY_EMPTY_V ? b->empty_s + dt : 0;
    b->empty = b->empty_s >= 3;
    b->known = true;
}

bool battery_low(const battery_t *b) { return b->known && !b->external && b->percent < BATTERY_LOW; }

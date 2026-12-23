#include "sim_board.h"
#include "board_api.h"
#include "card.h"
#include "instrument.h"
#include "sdcard.h"
#include "sensors.h"
#include "sim_wire.h"
#include "sizing.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

sim_t sim;
uint32_t sim_clock;
char sim_log[1 << 20];
static int log_len;
void (*sim_hook)(void);
bool sim_in_card_wait;
static float block_us;

#define MA_PER_V_ON (1000.0f / 3 / 732 * 100)
#define SCALE_OFF (1552.0f / 732.0f)

uint32_t board_ms(void) { return sim.ms; }
uint32_t board_lock(void) { return 0; }
void board_unlock(uint32_t k) { (void)k; }
void board_laser_kill(void) { sim.enable = false; }
void board_base_set(uint16_t code) { sim.signal.base_code = code; }
void board_leds(bool blue, bool yellow)
{
    static int was;
    int on = blue | yellow << 1;
    for (int i = 0; i < 2; i++) {
        if (on >> i & 1)
            sim.lit_ms[i] = sim.ms;
        sim.blinks[i] += (on & ~was) >> i & 1;
    }
    was = on;
    sim.leds = (sim.lit_ms[0] && sim.ms - sim.lit_ms[0] < 1000) | (sim.lit_ms[1] && sim.ms - sim.lit_ms[1] < 1000) << 1;
}
float board_read_5v(void) { return sim.supply_v - (sim.pump_on ? sim.pump_ma / 1000 : 0); }

void board_pump(bool on, float set_v)
{
    sim.pump_on = on;
    if (set_v > 3.1f)
        set_v = 3.1f;
    sim.pump_v = on ? 0.6f + 56 * (0.6f / 9.76f - (set_v - 0.6f) / 49.2f) : 0;
}

/* Voltage across R43 */
float board_read_jp1_v(void)
{
    if (!sim.arm || sim.jp1)
        return 0.002f;
    return sim.c29_v * 820 / 1552;
}

static void put_word(uint8_t *b, int v)
{
    b[0] = (uint8_t)(v >> 8);
    b[1] = (uint8_t)v;
    uint8_t c = 0xFF;
    for (int i = 0; i < 2; i++) {
        c ^= b[i];
        for (int k = 0; k < 8; k++)
            c = (uint8_t)(c & 0x80 ? c << 1 ^ 0x31 : c << 1);
    }
    b[2] = c;
}

bool board_read_flow(uint8_t raw[9])
{
    if (!sim.flow_sensor)
        return false;
    /* 1006.5 hPa and 25 C, see the air sensor below */
    float dp = (FLOW_R1_DEFAULT * sim.flow + FLOW_R2_DEFAULT * sim.flow * sim.flow) * 1006.5f / 966;
    put_word(raw, (int)lroundf(dp * 240));
    put_word(raw + 3, 25 * 200);
    put_word(raw + 6, 240);
    return true;
}

/* The worked example of the Bosch data sheet: 25.08 C, 1006.5 hPa */
bool board_read_air_cal(uint8_t a[26], uint8_t b[7])
{
    static const int v[] = {27504, 26435, -1000, 36477, -10685, 3024, 2855,
                            140, -7, 15500, -14600, 6000};
    memset(a, 0, 26);
    for (int i = 0; i < 12; i++) {
        a[2 * i] = (uint8_t)v[i];
        a[2 * i + 1] = (uint8_t)(v[i] >> 8);
    }
    a[25] = 75;
    const uint8_t h[] = {0x72, 0x01, 0, 0x13, 0x29, 0x03, 30};
    memcpy(b, h, 7);
    return true;
}

bool board_read_air(uint8_t raw[8])
{
    uint32_t t = 519888, p = 415148;
    const uint8_t r[8] = {(uint8_t)(p >> 12), (uint8_t)(p >> 4), (uint8_t)(p << 4),
                          (uint8_t)(t >> 12), (uint8_t)(t >> 4), (uint8_t)(t << 4), 0x6A, 0};
    memcpy(raw, r, 8);
    return true;
}

bool board_write(const char *t, int len)
{
    if (!sim.usb || (sim.usb_rate && sim.usb_queue + len > 8192))
        return false;
    sim.usb_queue += sim.usb_rate ? len : 0;
    if (log_len + len >= (int)sizeof sim_log) {
        /* keep the newest half */
        memmove(sim_log, sim_log + log_len / 2, (size_t)(log_len - log_len / 2));
        log_len -= log_len / 2;
    }
    memcpy(sim_log + log_len, t, (size_t)len);
    log_len += len;
    sim_log[log_len] = 0;
    return true;
}

int board_write_room(void)
{
    int room = sim.usb_rate ? 8192 - sim.usb_queue : 8192;
    return !sim.usb ? -1 : room < 0 ? 0 : room;
}

bool board_power_up(void) { return sim.power_up; }

bool board_clock_read(date_t *d)
{
    *d = date_from_unix(sim_clock);
    return sim.crystal && sim_clock;
}

bool board_clock_write(const date_t *d)
{
    if (sim.crystal)
        sim_clock = unix_from_date(d);
    return sim.crystal;
}

bool board_cover_needed(void) { return cover_log_needed(sim.cover_log); }

bool board_store_cover_needed(bool needed)
{
    int i = cover_log_next(sim.cover_log);
    uint32_t w = needed ? COVER_NEEDED : COVER_FINE;
    sim.lit_store |= sim.current_ma > 1 || sim.enable;
    sim.cover_stores++;
    if (sim.flash_trouble == 1)
        return false;
    if (i == COVER_RECORDS) {
        memset(sim.cover_log, 0xFF, sizeof sim.cover_log);
        i = 0;
    }
    sim.cover_log[i][0] = w;
    sim.cover_log[i][1] = sim.flash_trouble == 2 ? 0xFFFFFFFF : w;
    return sim.flash_trouble == 0;
}

const void *board_stored_config(void) { return sim.flash; }
bool board_store_config(const void *d, uint32_t n)
{
    memset(sim.flash, 0xFF, sizeof sim.flash);
    memcpy(sim.flash, d, n);
    sim.stores++;
    return true;
}

void sim_clear(void) { log_len = 0; sim_log[0] = 0; }
bool sim_saw(const char *t) { return strstr(sim_log, t) != NULL; }

double sim_value(const char *name)
{
    char key[64];
    snprintf(key, sizeof key, "\"%s\":", name);
    char *p = sim_log, *last = NULL;
    while ((p = strstr(p, key)))
        last = p += strlen(key);
    return last && strncmp(last, "null", 4) ? atof(last) : NAN;
}

void sim_command(const char *t)
{
    char line[COMMAND_MAX];
    snprintf(line, sizeof line, "%s", t);
    instrument_command(line);
}

void sim_reset(uint64_t seed)
{
    uint8_t keep[sizeof sim.flash];
    memcpy(keep, sim.flash, sizeof keep);
    uint32_t log[COVER_RECORDS][2];
    memcpy(log, sim.cover_log, sizeof log);
    memset(&sim, 0, sizeof sim);
    memcpy(sim.cover_log, log, sizeof log);
    memcpy(sim.flash, keep, sizeof keep);
    signal_init(&sim.signal, seed);
    sim.signal.light = 0;
    sim.trap = sim.sw1 = sim.sw2 = sim.jp1 = sim.diode = sim.temp_sensor = true;
    sim.laser_c = 28;
    sim.current_error = sim.imon_error = sim.trap_reflection = sim.efficiency = 1;
    sim.pump_gain = 0.5f;
    sim.supply_v = 5.02f;
    sim.pump_ma = 200;
    sim.flow_sensor = sim.usb = sim.power_up = sim.crystal = true;
    block_us = 0;
    sim_clear();
    sim_card_plug();
    sim_wire_reset();
    instrument_init();
}

static void step_ms(void)
{
    laser_in_t in = {0};
    laser_out_t out;
    sim.ms++;
    if (sim_clock && sim.crystal && sim.ms % 1000 == 0)
        sim_clock++;
    sim.usb_queue = sim.usb_queue > sim.usb_rate ? sim.usb_queue - sim.usb_rate : 0;

    /* hardware: any open switch drops LASER_ARM and discharges C29 */
    bool arm = sim.enable && sim.trap && sim.sw1 && sim.sw2;
    if (sim.arm && !arm) { /* COVER_OK falls: the interrupt drops LASER_EN */
        sim.enable = false;
        instrument_cover_interrupt();
    }
    sim.arm = arm;
    float aim = arm && sim.set_connected ? fmaxf(0.2f, sim.set_v) / 3 : 0;
    sim.c29_v = arm ? sim.c29_v + (aim - sim.c29_v) / 31 : 0;
    float ma = sim.c29_v * 3 * MA_PER_V_ON / (sim.jp1 ? 1 : SCALE_OFF);
    sim.current_ma = arm && sim.diode ? ma * sim.current_error : 0;
    sim.light_ms += sim.current_ma > 5;
    float light = sim.efficiency * fmaxf(0, sim.current_ma - 60) / 70;
    sim.signal.light = light;

    /* pins */
    in.cover_ok = arm;
    if (sim.enable)
        in.cover_mid = (sim.trap && sim.sw1) || !sim.sw2;
    else
        in.cover_mid = !(sim.trap && sim.sw1) && !sim.sw2;
    in.current_ma = sim.current_ma * sim.imon_error + 0.4f;
    float r = expf(3435 * (1 / (sim.laser_c + 273.15f) - 1 / 298.15f));
    in.temp_ratio = sim.temp_sensor ? r / (1 + r) : 0.999f;
    in.monitor_v = fminf(3.3f, 1.2f * light * sim.trap_reflection);

    /* air */
    float q = sim.pump_on ? sim.pump_gain * fmaxf(0, sim.pump_v - 0.6f) : 0;
    sim.flow += (q - sim.flow) / 300;
    sim.signal.flow = fmaxf(sim.flow, 0.05f);

    block_us += 1000;
    if (block_us >= CAPTURE_BLOCK && !sim.samples_stop) {
        static uint16_t hi[CAPTURE_BLOCK], lo[CAPTURE_BLOCK];
        /* a constant level says as much with a fifth of the blocks */
        block_us -= CAPTURE_BLOCK * (sim.quiet_signal ? 5 : 1);
        if (sim.quiet_signal) {
            double l = (REST_NA + sim.signal.stray_na * light) / LO_NA_PER_COUNT;
            double h = 16 * l - 15 * sim.signal.base_code;
            for (int i = 0; i < CAPTURE_BLOCK; i++) {
                lo[i] = (uint16_t)fmin(4095, l + (i & 1));
                hi[i] = (uint16_t)fmax(25, fmin(4070, h + (i & 3)));
            }
        } else {
            signal_make(&sim.signal, hi, lo, CAPTURE_BLOCK);
        }
        instrument_samples(hi, lo);
    }
    instrument_ms(&in, &out);
    sim.enable = out.enable;
    sim.set_connected = out.set_connected;
    sim.set_v = out.set_v;
}

static void hook(void)
{
    if (sim_hook)
        sim_hook();
}

/* Time goes on while the main loop waits for the card. */
void card_wait(void)
{
    step_ms();
    instrument_drain();
    sim_in_card_wait = true;
    hook();
    sim_in_card_wait = false;
}

void sim_run(int ms)
{
    for (uint32_t end = sim.ms + (uint32_t)ms; (int32_t)(end - sim.ms) > 0;) {
        step_ms();
        instrument_poll();
        hook();
    }
}

void sim_lift_cover(void)
{
    sim.sw1 = sim.sw2 = false;
    sim_run(100);
    sim.sw1 = sim.sw2 = true;
    sim_run(100);
}

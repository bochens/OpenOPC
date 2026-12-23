#include "sim_board.h"
#include "instrument.h"
#include "fan.h"
#include "sizing.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define QUEUE 2048
#define AMP_SPREAD 2.55f /* us squared */

sim_t sim;
char sim_log[1 << 20];
static int log_len, port_bytes[2];
void (*sim_hook)(void);
static float block_us;
static int ports = PORT_BOTH;

uint32_t board_ms(void) { return sim.ms; }
uint32_t board_lock(void) { return 0; }
void board_unlock(uint32_t k) { (void)k; }
void board_laser_kill(void) { sim.line = LINE_LOW; sim.set_connected = false; }
void board_base_set(uint16_t code) { sim.signal.base_code = code; }
void board_light(bool on) { sim.lamp = on; }
float board_read_5v(void) { return sim.supply_v; }
float board_read_temp(void) { return sim.laser_c; }
uint32_t board_fan_pulses(void) { return (uint32_t)sim.fan_count; }

void board_fan(bool on, float volts)
{
    sim.fan_on = on;
    sim.fan_v = on ? volts : 0;
}

/* ---- serial and USB ---- */

void board_port(int p) { ports = p; }

int board_write_room(void)
{
    int room = QUEUE;
    if (!(ports & sim.listening))
        return -1;
    for (int i = 0; i < 2; i++)
        if (ports & sim.listening & (1 << i) && sim.rate[i] && QUEUE - sim.queue[i] < room)
            room = QUEUE - sim.queue[i];
    return room;
}

bool board_write(const char *t, int len)
{
    bool all = true, any = false;
    for (int i = 0; i < 2; i++) {
        if (!(ports & sim.listening & (1 << i)))
            continue;
        if (len > QUEUE - (sim.rate[i] ? sim.queue[i] : 0)) {
            all = false;
            continue;
        }
        sim.queue[i] += sim.rate[i] ? len : 0;
        port_bytes[i] += len;
        any = true;
    }
    if (!any)
        return false;
    if (log_len + len >= (int)sizeof sim_log) {
        /* keep the newest half */
        memmove(sim_log, sim_log + log_len / 2, (size_t)(log_len - log_len / 2));
        log_len -= log_len / 2;
    }
    memcpy(sim_log + log_len, t, (size_t)len);
    log_len += len;
    sim_log[log_len] = 0;
    return all;
}

int sim_bytes(int port) { return port_bytes[port == PORT_USB]; }

/* ---- flash ---- */

bool board_cover_needed(void) { return cover_log_needed(sim.cover_log); }

bool board_store_cover_needed(bool needed)
{
    int i = cover_log_next(sim.cover_log);
    uint32_t w = needed ? COVER_NEEDED : COVER_FINE;
    sim.lit_store |= sim.mw > 0 || sim.line == LINE_HIGH;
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
    sim.lit_store |= sim.mw > 0 || sim.line == LINE_HIGH;
    memset(sim.flash, 0xFF, sizeof sim.flash);
    memcpy(sim.flash, d, n);
    sim.stores++;
    return true;
}

/* ---- helpers for tests ---- */

void sim_clear(void) { log_len = port_bytes[0] = port_bytes[1] = 0; sim_log[0] = 0; }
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

void sim_command_from(const char *t, int port)
{
    char line[COMMAND_MAX];
    snprintf(line, sizeof line, "%s", t);
    instrument_command(line, port);
}

void sim_command(const char *t) { sim_command_from(t, PORT_USB); }

void sim_blank(void)
{
    memset(sim.flash, 0xFF, sizeof sim.flash);
    memset(sim.cover_log, 0xFF, sizeof sim.cover_log);
}

void sim_reset(uint64_t seed)
{
    sim_t was = sim;
    memset(&sim, 0, sizeof sim);
    memcpy(sim.cover_log, was.cover_log, sizeof sim.cover_log);
    memcpy(sim.flash, was.flash, sizeof sim.flash);
    signal_init(&sim.signal, seed);
    sim.signal.light = 0;
    sim.signal.white_na = 0.045;
    sim.signal.blue_na = 0.07;
    sim.sw1 = sim.sw2 = sim.loop = true;
    sim.ohm = 1083;             /* R36 = 3.9 kohm: 30.8 mA */
    sim.laser_c = 25;
    sim.threshold_25 = 18.5f;
    sim.mw_per_ma = 1;
    sim.monitor_v_per_mw = 0.32f;
    sim.current_error = sim.imon_error = 1;
    sim.ok_line = sim.mid_line = sim.mid2_line = -1;
    sim.stray_na = 29;
    sim.supply_v = 5.02f;
    sim.fan_turns = true;
    sim.fan_gain = 0.71f;
    sim.sheet_um = 21;
    sim.listening = PORT_BOTH;
    block_us = 0;
    sim_clear();
    instrument_init();
}

/* ---- one millisecond ---- */

static bool stuck(int line, bool level) { return line < 0 ? level : line; }

static void laser_circuit(void)
{
    bool high = sim.line == LINE_HIGH;
    bool arm = high && sim.loop && sim.sw1 && sim.sw2;
    if (sim.arm && !arm) { /* COVER_OK falls: the interrupt drops LASER_EN */
        board_laser_kill();
        instrument_cover_interrupt();
    }
    sim.arm = arm;
    float to = (arm || sim.u8_stuck) && !sim.no_supply ? sim.supply_v : 0;
    sim.las_v += (to - sim.las_v) * (to > sim.las_v ? 0.7f : 0.3f);
    /* the clamp Q2 holds the setting at zero while the line is low */
    float aim = arm && sim.set_connected ? fmaxf(0.2f, sim.set_v) / 3 : 0;
    sim.c37_v = arm ? sim.c37_v + (aim - sim.c37_v) / 31 : 0;
    float ma = sim.las_v > 3 ? sim.c37_v / sim.ohm * 100 / 3.3f * 1000 * sim.current_error : 0;
    if (sim.load == LOAD_NOTHING)
        ma = 0;
    if (sim.load == LOAD_LASER_IN_GAUGE)
        ma = fminf(ma, 6);
    sim.current_ma = fminf(ma, 41); /* R43 */
    /* the maker's curves: 18.5 mA at 25 C, 23 at 50 C, 30 at 70 C */
    float t = sim.laser_c - 25, th = sim.threshold_25 + 0.12f * t + 0.0025f * t * fabsf(t);
    bool laser = sim.load == LOAD_LASER || sim.load == LOAD_LASER_IN_GAUGE;
    sim.mw = laser ? fmaxf(0, sim.current_ma - th) * sim.mw_per_ma : 0;
    sim.light_ms += sim.mw > 0.1f;
}

static void read_pins(laser_in_t *in)
{
    static uint32_t rough;
    bool high = sim.line == LINE_HIGH;
    /* before SW1: driven through the loop, else pulled up, unless both
     * switches lead to the pull-down */
    bool mid = sim.line != LINE_LET_GO && sim.loop ? high : !(sim.sw1 && sim.sw2);
    /* between the switches, nothing holds the level when both are open */
    if (sim.sw1)
        sim.floating = mid;
    else if (sim.sw2)
        sim.floating = false;
    rough = rough * 1664525 + 1013904223;
    if (!sim.sw1 && !sim.sw2)
        sim.floating = rough >> 31;
    bool mid2 = sim.floating;
    *in = (laser_in_t){
        .cover_ok = stuck(sim.ok_line, sim.arm),
        .cover_mid = stuck(sim.mid_line, mid),
        .cover_mid2 = stuck(sim.mid2_line, mid2),
        .current_ma = sim.current_ma * sim.imon_error + 0.05f,
        .supply_v = sim.las_v,
        .monitor_v = fminf(3.3f, sim.mw * sim.monitor_v_per_mw + 0.004f),
    };
    if (sim.want_lid) {
        /* As board_look does: the wire is pulled down, let go and read, then
         * pulled up, let go and read. */
        bool m = stuck(sim.mid_line, mid);
        bool held = sim.sw1 || sim.sw2;
        bool after_down = stuck(sim.mid2_line, held ? mid2 : false);
        bool after_up = stuck(sim.mid2_line, held ? mid2 : true);
        in->lid_fresh = true;
        in->sw1_open = m && !after_down;
        in->sw2_open = m && after_up;
    }
}

static void step_ms(void)
{
    laser_in_t in;
    laser_out_t out;
    sim.ms++;
    for (int i = 0; i < 2; i++)
        sim.queue[i] = sim.queue[i] > sim.rate[i] ? sim.queue[i] - sim.rate[i] : 0;

    laser_circuit();
    read_pins(&in);
    float light = sim.mw / 5;
    sim.signal.light = light;
    sim.signal.stray_na = sim.stray_na;

    /* air */
    bool turning = sim.fan_on && sim.fan_turns;
    float v = turning ? sim.fan_gain * fmaxf(0, sim.fan_v - 0.95f) : 0;
    sim.speed += (v - sim.speed) / 300;
    sim.fan_count += turning ? 0.3f : 0;
    sim.signal.flow = fmaxf(sim.speed, 0.02f) * JET_MM2;
    /* The amplifier lengthens each scatter signal. 1.025: average over the jet in signal.c */
    float sd = sim.sheet_um / 4 / fmaxf(sim.speed, 0.02f);
    sim.signal.width_us = 4 * sqrtf(sd * sd + AMP_SPREAD) / 1.025f * sim.signal.flow;

    block_us += 1000;
    while (block_us >= CAPTURE_BLOCK && !sim.samples_stop) {
        static uint16_t hi[CAPTURE_BLOCK], lo[CAPTURE_BLOCK];
        /* a constant level says as much with a fifth of the blocks */
        block_us -= CAPTURE_BLOCK * (sim.quiet_signal ? 10 : 1);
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
    sim.line = out.line;
    sim.set_connected = out.set_connected;
    sim.set_v = out.set_v;
    sim.want_lid = out.want_lid;
    instrument_poll();
    if (sim_hook)
        sim_hook();
}

void sim_run(int ms)
{
    while (ms--)
        step_ms();
}

void sim_lift_lid(void)
{
    sim.sw1 = sim.sw2 = false;
    sim_run(300);
    sim.sw1 = sim.sw2 = true;
    sim_run(200);
}

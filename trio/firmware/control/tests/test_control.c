/* The control processor's whole program against a simulated instrument: laser
 * circuit, pump, nozzle, sensors, supplies, flash, clock and the counter. */
#include "air.h"
#include "battery.h"
#include "bias.h"
#include "check.h"
#include "clock.h"
#include "control.h"
#include "control_board.h"
#include "cooling.h"
#include "permit.h"
#include "link.h"
#include "sensors.h"
#include "settings.h"
#include "sim_lasers.h"
#include "sim_power.h"
#include "sim_wire.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

int checks_failed;

static struct {
    uint32_t ms;
    lasers_out_t out;
    bool pump_on, bias_on, trig, reset, counting_led, warn_led;
    float pump_set, bias_set;         /* after the filters */
    float pump_v, bias_v, air_speed;  /* m/s */
    float inside_c, room_pa, ripple;
    float clogged;                    /* 1: normal. More: full filters */
    bool pump_stuck, hose_off, no_nozzle, no_flow, no_weather, pump_broken, bias_broken;
    bool counter_dead;
    uint32_t counter_samples, booted_ms, resets;
    bool reset_revives;
    /* flash */
    uint32_t keep[KEEP_RECORDS][2];
    uint8_t settings[2048];
    int keeps, erases;
    bool flash_bad;
    uint32_t flash_while_on;
    /* clock */
    bool clock_runs, clock_set;
    uint32_t clock_at, clock_ms;
    /* what came over the link */
    link_t link;
    char log[1 << 16];
    int log_n;
    link_air_t air;
    link_guide_t guide;
    link_calibration_t cal;
    uint32_t airs, closes, close_ms;
    uint32_t lasers_dark_ms, pump_dark_ms;
    float lit;
    uint32_t wrong_ms;
    float fan, fan_rpm, fan_pulse, pump_c;
    bool fan_stuck, no_pump_temp, button;
    bool any_order, may;              /* may: pressed since the power-up and the last open cover */
    uint32_t alive;
    bool auto_may;                    /* autostart needs no press */
    uint32_t hot_ms, open_ms;
    int pulses;
    bool watchdog;                    /* what the next restart comes from */
} b;

/* ---- the board ---- */

uint32_t board_ms(void) { return b.ms; }
uint32_t board_lock(void) { return 0; }
void board_unlock(uint32_t k) { (void)k; }
void board_leds(bool a, bool f) { b.counting_led = a; b.warn_led = f; }
void board_trig(bool high) { b.trig = high; }
bool board_power_up(void) { return !b.watchdog; }
void board_counter_reset(bool hold)
{
    if (hold && !b.reset) {
        b.resets++;
        CHECK(!b.out.enable, "the counter is reset with the lasers on");
        if (b.reset_revives)
            b.counter_dead = false;
    }
    if (!hold)
        b.booted_ms = b.ms;
    b.reset = hold;
}
static float want_pump, want_bias;
void board_pump(bool on, float v) { b.pump_on = on; want_pump = v; }
void board_bias(bool on, float v) { b.bias_on = on; want_bias = v; }

supplies_t board_supplies(void)
{
    float in = plant.input_v;
    return (supplies_t){in, fminf(9.13f, in - 0.3f), 6.17f, b.pump_v, b.bias_v};
}

static bus_t wires_at;
void board_wires(bus_t w) { wires_at = w; }
/* The outside sensor is Light's simulated one. The charger is sim_power.c. */
void board_wire(wire_t w, bool high) { wires_at == BUS_AIR ? sim_wire_set(w, high) : charger_wire(w, high); }
bool board_wire_high(wire_t w) { return wires_at == BUS_AIR ? sim_wire_level(w) : charger_level(w); }
void board_wire_wait(void) {}
void board_fan(float share) { b.fan = share >= 0 && share <= 1 ? share : 1; }
int board_fan_pulses(void) { int n = b.pulses; b.pulses = 0; return n; }
bool board_button(void) { return b.button; }
float board_pump_ratio(void)
{
    if (b.no_pump_temp)
        return 1;
    float r = expf(3435 * (1 / (b.pump_c + 273.15f) - 1 / 298.15f));
    return r / (1 + r);
}

static float density(void) { return air_density(b.room_pa, b.inside_c, 45); }

bool board_read_nozzle(uint8_t raw[4])
{
    if (b.no_nozzle)
        return false;
    float pa = 0.5f * density() * b.air_speed * b.air_speed * (1 + b.ripple * noise()) + 4 * noise();
    int p = (int)lroundf((pa + 10000) * 13107.2f / 20000 + 1638.4f), t = (int)((b.inside_c + 50) * 2047 / 200);
    raw[0] = (uint8_t)(p >> 8);
    raw[1] = (uint8_t)p;
    raw[2] = (uint8_t)(t >> 3);
    raw[3] = (uint8_t)(t << 5);
    return true;
}

static uint8_t crc8(const uint8_t *x)
{
    uint8_t c = 0xFF;
    for (int i = 0; i < 2; i++) {
        c ^= x[i];
        for (int k = 0; k < 8; k++)
            c = (uint8_t)(c & 0x80 ? c << 1 ^ 0x31 : c << 1);
    }
    return c;
}

bool board_read_flow(uint8_t raw[9])
{
    if (b.no_flow)
        return false;
    int v[3] = {(int)(b.hose_off ? 0 : 27 * b.air_speed / 75 * 240), (int)(b.inside_c * 200), 240};
    for (int i = 0; i < 3; i++) {
        raw[3 * i] = (uint8_t)(v[i] >> 8);
        raw[3 * i + 1] = (uint8_t)v[i];
        raw[3 * i + 2] = crc8(raw + 3 * i);
    }
    return true;
}

/* The numbers of the example in the sensor's data sheet, humidity made up */
bool board_read_air_cal(uint8_t a[26], uint8_t h[7])
{
    static const uint16_t w[12] = {27504, 26435, (uint16_t)-1000, 36477, (uint16_t)-10685, 3024, 2855, 140,
                                   (uint16_t)-7, 15500, (uint16_t)-14600, 6000};
    memset(a, 0, 26);
    for (int i = 0; i < 12; i++) {
        a[2 * i] = (uint8_t)w[i];
        a[2 * i + 1] = (uint8_t)(w[i] >> 8);
    }
    a[25] = 75;
    static const uint8_t hum[7] = {0x72, 0x01, 0, 0x13, 0x29, 0x03, 0x1E};
    memcpy(h, hum, 7);
    return !b.no_weather;
}
bool board_read_air(uint8_t raw[8])
{
    if (b.no_weather)
        return false;
    /* steps of the converter for this temperature: 25.08 C at 519888, about 5 mC per 16 */
    int t = (int)(519888 + (b.inside_c - 25.08f) * 3130), p = 415148;
    static const uint8_t none[8];
    memcpy(raw, none, 8);
    raw[0] = (uint8_t)(p >> 12), raw[1] = (uint8_t)(p >> 4), raw[2] = (uint8_t)(p << 4);
    raw[3] = (uint8_t)(t >> 12), raw[4] = (uint8_t)(t >> 4), raw[5] = (uint8_t)(t << 4);
    raw[6] = 0x6E, raw[7] = 0;
    return true;
}

bool board_clock_read(date_t *d)
{
    if (!b.clock_set)
        return false;
    *d = date_from_unix(b.clock_at + (b.ms - b.clock_ms) / 1000);
    return true;
}
uint32_t board_last_alive(void) { return b.alive; }
void board_alive(uint32_t unix_s) { b.alive = unix_s; }
bool board_clock_write(const date_t *d)
{
    if (!b.clock_runs)
        return false;
    b.clock_set = true;
    b.clock_at = unix_from_date(d);
    b.clock_ms = b.ms;
    return true;
}

static void flash_used(void) { b.flash_while_on += b.out.enable; }
const void *board_stored_settings(void) { return b.settings; }
bool board_store_settings(const void *data, uint32_t n)
{
    flash_used();
    CHECK(n <= sizeof b.settings, "settings need %u bytes", (unsigned)n);
    memcpy(b.settings, data, n);
    return !b.flash_bad;
}
keep_t board_kept(void) { return keep_read((const uint32_t(*)[2])b.keep); }
bool board_keep(keep_t k)
{
    flash_used();
    b.keeps++;
    if (b.flash_bad)
        return false;
    int i = keep_next((const uint32_t(*)[2])b.keep);
    if (i == KEEP_RECORDS) {
        CHECK(!board_kept().locked, "erased a lock");
        memset(b.keep, 0xFF, sizeof b.keep);
        b.erases++;
        i = 0;
    }
    keep_record(k, b.keep[i]);
    return true;
}

/* Everything the counter receives */
bool board_send(const uint8_t *p, int n)
{
    CHECK(n > 0, "empty packet");
    if (b.reset || b.counter_dead)
        return true;
    for (int i = 0; i < n; i++)
        switch (link_feed(&b.link, p[i])) {
        case LINK_LINE:
            CHECK(b.link.data[0] == '{' && b.link.data[b.link.length - 1] == '\n' && !strstr((char *)b.link.data, "too long"), "%s", b.link.data);
            if (b.log_n + b.link.length < (int)sizeof b.log) {
                memcpy(b.log + b.log_n, b.link.data, b.link.length + 1u);
                b.log_n += b.link.length;
            }
            break;
        case LINK_AIR:
            CHECK(link_struct(&b.link, &b.air, sizeof b.air), "wrong size");
            b.airs++;
            break;
        case LINK_GUIDE:
            CHECK(link_struct(&b.link, &b.guide, sizeof b.guide), "wrong size");
            break;
        case LINK_CALIBRATION:
            CHECK(link_struct(&b.link, &b.cal, sizeof b.cal), "wrong size");
            break;
        case LINK_CLOSE:
            b.closes++;
            b.close_ms = b.ms;
            CHECK(!b.out.enable && !b.pump_on, "told to close the file before lasers and pump were off");
            break;
        }
    return true;
}

/* ---- time ---- */

static void to_control(link_type_t type, const void *data, int n)
{
    uint8_t p[LINK_MAX + LINK_EXTRA];
    int len = link_pack(p, type, data, n);
    for (int i = 0; i < len; i++)
        control_byte(p[i]);
}

static void air_ms(void)
{
    b.pump_set += (want_pump - b.pump_set) / 10;
    b.bias_set += (want_bias - b.bias_set) / 10;
    float pump = b.pump_on && !b.pump_broken ? fminf(10.99f - 2.404f * b.pump_set, plant.input_v - 0.4f) : 0;
    b.pump_v += (pump - b.pump_v) / 20;
    float bias = b.bias_on ? (b.bias_broken ? 150 : 184.2f - 25.79f * b.bias_set) : 0;
    b.bias_v += (bias - b.bias_v) / (bias > b.bias_v ? 80.0f : 600.0f);
    /* A vane pump: it needs 3.6 V to turn, then 6 V give 80 m/s */
    static bool turns;
    turns = b.pump_v > (turns ? 2.0f : 3.6f) && !b.pump_stuck;
    float speed = turns ? 80 * (b.pump_v - 1) / 5 / sqrtf(b.clogged) : 0;
    b.air_speed += (speed - b.air_speed) / 300;
    b.fan_rpm += ((b.fan_stuck || b.fan <= 0 ? 0 : 2000 + 8000 * b.fan) - b.fan_rpm) / 400;
    b.fan_pulse += b.fan_rpm / 30000;
    if (b.fan_pulse >= 1) {
        b.fan_pulse -= 1;
        b.pulses++;
    }
}

static void step(void)
{
    b.ms++;
    plant_ms(&b.out);
    air_ms();
    charger_ms();
    lasers_in_t in = plant.in;
    bool before = b.out.enable;
    control_ms(&in, &b.out);
    if (before && !plant.in.cover_ok)
        control_cover_interrupt();
    bool up = !b.counter_dead && !b.reset && b.ms - b.booted_ms > 1500;
    if (up && b.ms % 10 == 0) {
        link_sensors_t p = {LINK_VERSION, b.counter_samples += 30000, plant.in.stray, plant.in.stray * 0.6f};
        to_control(LINK_SENSORS, &p, sizeof p);
    }
    control_poll();
    b.lit = plant.ma[0] + plant.ma[1] + plant.ma[2];
    /* A fault needs some ms to be noticed */
    b.wrong_ms = b.trig && !(b.lit > 60 && b.pump_on && b.bias_on) ? b.wrong_ms + 1 : 0;
    CHECK(b.wrong_ms < 150, "counting allowed without light or air");
    CHECK(!(b.lit > 3 && (plant.open1 || plant.open2)) || b.ms - b.lasers_dark_ms < 200, "current with the cover open");
    b.may |= b.button;
    CHECK(b.lit < 3 || b.may, "lasers on without the button");
    b.open_ms = b.lit < 3 && plant.open1 && plant.open2 ? b.open_ms + 1 : 0;
    if (b.open_ms > 200)
        b.may = b.auto_may;
    b.hot_ms = b.lit > 3 && b.fan_rpm < 500 ? b.hot_ms + 1 : 0;
    CHECK(b.hot_ms < 6000, "lasers on without a fan");
    if (b.lit < 3 || !(plant.open1 || plant.open2))
        b.lasers_dark_ms = b.ms;
}

static void run(int ms) { while (ms-- > 0) step(); }
static void cover(bool open) { plant.open1 = plant.open2 = open; }
static void clear(void) { b.log_n = 0; b.log[0] = 0; }
static bool told(const char *what) { return strstr(b.log, what) != NULL; }
static bool until(const char *what, int ms)
{
    while (ms-- > 0 && !told(what))
        step();
    return told(what);
}
static void press(void)
{
    b.button = true;
    run(100);
    b.button = false;
    run(100);
}
/* A start that somebody next to the instrument asks for */
static void allow(void)
{
    if (!(b.air.state & STATE_PERMIT))
        press();
    /* with random faults, one may come at this moment and take it back */
    CHECK(b.air.state & STATE_PERMIT || b.any_order, "the button gives no permission");
}
static void say_only(const char *line) { clear(); to_control(LINK_COMMAND, line, (int)strlen(line)); }
/* With a fresh press before anything that starts the lasers */
static void say(const char *line)
{
    bool starts = !strcmp(line, "start") || !strncmp(line, "laser on", 8) || !strncmp(line, "laser focus", 11) || !strncmp(line, "laser test", 10) ||
                  (!strncmp(line, "aim ", 4) && strcmp(line, "aim end"));
    if (starts && !(b.air.state & STATE_BUSY)) {
        if (b.air.state & STATE_PERMIT)
            press(); /* takes it back */
        allow();
    }
    say_only(line);
}
static void ok(const char *line) { say(line); CHECK(until("\"type\":\"ok\"", 5000), "%s: %s", line, b.log); }
static void refused(const char *line, const char *why)
{
    say(line);
    CHECK(until("\"type\":\"error\"", 5000) && told(why), "%s: %s", line, b.log);
}

/* After an hour without power, or a shorter time */
static void power_up_after(uint32_t away_s)
{
    b.clock_at += away_s;
    memset(&b.out, 0, sizeof b.out);
    b.pump_on = b.bias_on = b.trig = false;
    b.booted_ms = b.ms;
    b.may = b.auto_may;
    b.air.state = 0;
    memset(&b.link, 0, sizeof b.link);
    control_init();
}
static void power_up(void) { power_up_after(3600); }

static void fresh(uint64_t seed)
{
    memset(&b, 0, sizeof b);
    memset(b.keep, 0xFF, sizeof b.keep);
    plant_start(seed);
    b.inside_c = b.pump_c = 32;
    sim_wire_reset();
    sim_wire.temp_c = 24;
    sim_wire.humidity = 55;
    charger_reset();
    b.room_pa = 100650;
    b.clogged = 1;
    b.ripple = 0.02f;
    b.clock_runs = true;
    power_up();
}

/* From a new instrument to one that measures, as in the README */
static void set_up(void)
{
    cover(true);
    run(3000);
    cover(false);
    run(1000);
    ok("time 1800000000");
    static const char *const steps[] = {"laser on 66 80 90", "laser on 76 90 110", "laser on 86 100 130", "laser on 96 110 150",
                                        "laser on 106 120 170", "laser on 110 125 190", "laser on 110 125 210", "laser on 110 125 230"};
    for (unsigned i = 0; i < sizeof steps / sizeof *steps; i++) {
        ok(steps[i]);
        run(9000);
        CHECK(b.lit > 200, "%s: %s", steps[i], b.log);
        ok("laser store");
    }
    run(2000);
    ok("laser stray store");
    ok("laser off");
    run(500);
    ok("set green_ma 105");
    ok("set red_ma 115");
    ok("set violet_ma 220");
    ok("set violet_v 160");
    ok("save");
}

/* ---- the tests ---- */

/* One press, one reading. Returns the time from the press to the dark laser. */
static uint32_t aim(const char *line, float share, bool good)
{
    uint32_t t = b.ms;
    say(line);
    float top[LASERS] = {0};
    while (b.ms - t < 12000 && !told("\"type\":\"aim\"") && !told("\"type\":\"error\"")) {
        step();
        for (int k = 0; k < LASERS; k++)
            top[k] = fmaxf(top[k], plant.ma[k]);
        CHECK(!b.pump_on && !b.bias_on && !b.trig, "the pump or the bias is on while aiming");
    }
    t = b.ms - t;
    CHECK(told("\"type\":\"aim\""), "%s: %s", line, b.log);
    run(200);
    int lit = 0;
    for (int k = 0; k < LASERS; k++) {
        CHECK(top[k] < laser_drivers[k].shine_ma * 1.1f, "%.0f mA", (double)top[k]);
        lit += top[k] > 3;
    }
    CHECK(lit == 1 && b.lit < 3, "%d lasers were on, %.0f mA now", lit, (double)b.lit);
    CHECK(!(b.air.state & (STATE_PERMIT | STATE_BUSY)), "a reading must end the permission");
    CHECK(b.guide.state == GUIDE_DONE && b.guide.passed == good, "%s: passed %u", line, b.guide.passed);
    CHECK_NEAR(b.guide.share, share, 0.03);
    return t;
}

static void guide(void)
{
    static const char *const name[LASERS] = {"green", "red", "violet"};
    char line[40];
    fresh(41);
    b.no_flow = true; /* it is fitted later */
    run(500);
    cover(true);
    run(3000);
    cover(false);
    run(1000);
    say_only("aim green blank");
    CHECK(until("press button 1", 1000) && b.lit < 3, "%s", b.log);
    refused("aim green height", "with the blank pin first");
    refused("aim blue height", "such as");
    for (int k = 0; k < LASERS; k++) {
        snprintf(line, sizeof line, "aim %s blank", name[k]);
        plant.pass[k] = 0.02f; /* a pin was left in */
        say(line);
        CHECK(until("is another pin in", 12000) && b.guide.state != GUIDE_DONE, "%s", b.log);
        run(300);
        CHECK(b.lit < 3 && b.guide.state == GUIDE_FAILED, "still on");
        plant.pass[k] = 1;
        uint32_t t = aim(line, 1, true);
        CHECK(t < 7000, "%u ms", t);
        CHECK(b.guide.have_ref >> k & 1, "no reference");
        for (int pin = PIN_HEIGHT; pin < PINS; pin++) {
            snprintf(line, sizeof line, "aim %s %s", name[k], pin == PIN_HEIGHT ? "height" : "centre");
            /* height: the turn gets smaller each time it went past, and past the middle at the smallest one is good */
            static const struct { float share; bool good; uint32_t turn; } look[2][8] = {
                {{0.02f, false, TURN_HOUR}, {0.08f, false, TURN_HOUR}, {0.97f, false, TURN_HALF}, {0.95f, false, TURN_HALF},
                 {0.02f, false, TURN_NUDGE}, {0.97f, false, TURN_FRONT}, {0.04f, true, TURN_HOUR}, {0.85f, true, TURN_HOUR}},
                {{0.3f, false, 0}, {0.7f, false, 0}, {0.2f, false, 0}, {0.8f, false, 0},
                 {0.4f, true, 0}, {0.02f, false, 0}, {0.97f, false, 0}, {0.52f, true, 0}}};
            for (int i = 0; i < 8; i++) {
                cover(true);
                run(1000);
                float share = look[pin - 1][i].share;
                plant.pass[k] = share;
                cover(false);
                run(500);
                if (i == 3) { /* each look is a power cut, for real */
                    cover(true);
                    power_up();
                    run(3000);
                    cover(false);
                    run(1000);
                }
                aim(line, share, look[pin - 1][i].good);
                CHECK(!!(b.guide.done & AIM_BIT(k, pin)) == look[pin - 1][i].good, "done %x", b.guide.done);
                CHECK(b.guide.turn == look[pin - 1][i].turn, "look %d: turn %u", i, b.guide.turn);
                CHECK(b.guide.was_far == (pin == PIN_CENTRE && i >= 5), "look %d: far %u", i, b.guide.was_far);
            }
        }
        plant.pass[k] = 1;
    }
    CHECK(b.guide.done == DONE_AIM, "%x", b.guide.done);
    CHECK(b.guide.aim_step == 1 + PINS * VIOLET + PIN_CENTRE, "%u", b.guide.aim_step);
    /* the power goes off in between */
    power_up();
    run(1000);
    CHECK(b.guide.done == DONE_AIM && b.guide.have_ref == 7 && b.guide.aim_step == 9, "forgotten: %x", b.guide.done);
    /* the cover ends a reading, and closing it starts nothing */
    cover(true);
    run(1000);
    cover(false);
    run(500);
    say("aim red height");
    run(2500);
    CHECK(b.lit > 3, "not lit: %s", b.log);
    cover(true);
    run(300);
    CHECK(b.lit < 3, "on with the cover open");
    cover(false);
    run(11000);
    CHECK(b.lit < 3 && b.guide.state == GUIDE_FAILED && !(b.air.state & STATE_PERMIT), "%s", b.log);
    cover(true);
    run(3000);
    cover(false);
    run(500);
    /* a second press, and `stop` */
    for (int i = 0; i < 2; i++) {
        say("aim red height");
        run(2500);
        CHECK(b.lit > 3, "not lit: %s", b.log);
        i ? say_only("stop") : press();
        run(300);
        CHECK(b.lit < 3 && b.guide.state == GUIDE_FAILED, "on after a stop");
        run(500);
    }
    /* no start by itself with a pin in: `aim_step` alone must stop it */
    b.auto_may = true;
    settings_t keep = *(const settings_t *)(const void *)b.settings, set = keep;
    set.autostart = 1;
    settings_seal(&set);
    memcpy(b.settings, &set, sizeof set);
    clear();
    power_up();
    run(30000);
    CHECK(told("an aiming step is open") && b.lit < 3 && !b.pump_on && !(b.air.state & STATE_FAULT), "%s", b.log);
    b.auto_may = false;
    memcpy(b.settings, &keep, sizeof keep);
    power_up();
    run(1500);
    ok("aim end");
    run(300);
    CHECK(b.guide.aim_step == 0, "%u", b.guide.aim_step);

    /* the air flow */
    say_only("flow test");
    CHECK(until("the flow sensor does not answer", 40000) && !(b.guide.done & DONE_FLOW), "%s", b.log);
    b.no_flow = false;
    run(1000);
    allow(); /* a press in front of it must not start a laser later */
    say_only("flow test");
    CHECK(until("\"type\":\"flow\"", 40000), "%s", b.log);
    run(200);
    CHECK_NEAR(b.guide.flow, 126, 3);
    run(300);
    CHECK(b.guide.passed && !b.pump_on && b.guide.done & DONE_FLOW && !(b.air.state & STATE_PERMIT) && b.lit < 3, "%s", b.log);
    b.hose_off = true;
    say_only("flow test");
    CHECK(until("\"type\":\"flow\"", 40000), "%s", b.log);
    run(500);
    CHECK(!b.guide.passed && b.guide.flow < 10 && !(b.guide.done & DONE_FLOW), "still done");
    b.hose_off = false;
    say_only("flow test");
    CHECK(until("\"type\":\"flow\"", 40000), "%s", b.log);
    run(500);
    CHECK(b.guide.passed, "%s", b.log);

    /* numbers from the counter */
    link_calibration_t c = b.cal;
    CHECK(c.version == LINK_VERSION && c.gap[0] == 1 && c.gain[2][5] == 1, "defaults");
    c.gap[0] = 1.08f;
    c.gain[RED][3] = 0.7f;
    c.sphere_um = 0.8f;
    c.done = DONE_CHECKED;
    to_control(LINK_CALIBRATION, &c, sizeof c);
    run(1500);
    CHECK(b.cal.gap[0] == 1 && !(b.guide.done & DONE_CHECKED), "checked before anything was stored");
    c.done = DONE_SPHERES;
    c.gap[1] = NAN;
    to_control(LINK_CALIBRATION, &c, sizeof c);
    run(1500);
    CHECK(b.cal.gap[0] == 1 && !(b.guide.done & DONE_SPHERES), "bad numbers taken");
    c.gap[1] = 0.95f;
    to_control(LINK_CALIBRATION, &c, sizeof c);
    run(1500);
    CHECK(b.cal.gap[0] == 1.08f && b.cal.gain[RED][3] == 0.7f && b.guide.done & DONE_SPHERES, "not taken");
    CHECK(b.air.flags & AIR_NOT_CALIBRATED, "calibrated without a check");
    c.done = DONE_CHECKED;
    to_control(LINK_CALIBRATION, &c, sizeof c);
    run(500);
    power_up();
    run(1500);
    CHECK(b.cal.gap[1] == 0.95f && b.guide.done == (DONE_AIM | DONE_FLOW | DONE_SPHERES | DONE_CHECKED), "%x", b.guide.done);
    CHECK(!(b.air.flags & AIR_NOT_CALIBRATED), "not calibrated");
    CHECK(!b.flash_while_on, "flash written with a laser on");
    /* aiming again: the spheres count no more */
    plant.pass[RED] = 0.1f;
    aim("aim red height", 0.1f, false);
    run(500);
    CHECK(b.guide.done == ((DONE_AIM & ~AIM_BIT(RED, PIN_HEIGHT)) | DONE_FLOW) && b.air.flags & AIR_NOT_CALIBRATED, "%x", b.guide.done);
    power_up();
    run(1500);
    CHECK(b.guide.done == ((DONE_AIM & ~AIM_BIT(RED, PIN_HEIGHT)) | DONE_FLOW) && b.air.flags & AIR_NOT_CALIBRATED,
          "calibrated again after a power cut: %x", b.guide.done);
    CHECK(b.guide.aim_step == 1 + PINS * RED + PIN_HEIGHT, "%u", b.guide.aim_step);

    /* every fault that ends an aiming */
    static const fault_t bad[] = {F_CURRENT_UP, F_CURRENT_FULL, F_CLAMP_OPEN, F_FUSE_LINE, F_TEMP_OPEN, F_TEMP_HOT, F_DIODE, F_NONE};
    for (unsigned i = 0; i < sizeof bad / sizeof *bad; i++) {
        fresh(50 + i);
        cover(true);
        run(3000);
        cover(false);
        run(1000);
        plant.fault = bad[i];
        plant.at = GREEN;
        say("aim green blank");
        run(1);
        b.counter_dead = bad[i] == F_NONE; /* it fell silent */
        run(8000);
        CHECK(b.lit < 3 && b.guide.state != GUIDE_DONE && !told("\"type\":\"aim\""), "%s: %s", fault_names[bad[i]], b.log);
    }
}

static void parts(void)
{
    /* link: any bytes in between, damage, cuts */
    static link_t l;
    uint8_t p[LINK_MAX + LINK_EXTRA], text[] = "status";
    plant_start(3);
    int got = 0, sent = 0;
    for (int i = 0; i < 20000; i++) {
        int n = link_pack(p, LINK_COMMAND, text, 6), hurt = pick(3);
        if (hurt == 0)
            p[pick(n)] ^= (uint8_t)(1 << pick(8));
        if (hurt == 1)
            n = pick(n);
        for (int k = 0; k < n; k++)
            if (link_feed(&l, p[k])) {
                got++;
                CHECK(l.type == LINK_COMMAND && l.length == 6 && !strcmp((char *)l.data, "status"), "damaged packet taken");
            }
        sent += hurt == 2;
        /* a length that was damaged may swallow the next ones: silence it */
        for (int k = 0; k < LINK_MAX + LINK_EXTRA && hurt != 2; k++)
            link_feed(&l, 0);
    }
    CHECK(got == sent, "%d of %d good packets", got, sent);
    CHECK(link_pack(p, LINK_LINE, p, LINK_MAX + 1) == 0 && link_pack(p, LINK_LINE, p, -1) == 0, "too long a packet");

    /* the nozzle's sensor, from its data sheet: 10% and 90% of 16384 are the ends */
    float pa, t;
    CHECK(nozzle_parse((uint8_t[]){0x06, 0x66, 0x60, 0x00}, &pa, &t), "refused");
    CHECK_NEAR(pa, -10000, 2);
    CHECK(nozzle_parse((uint8_t[]){0x20, 0x00, 0x60, 0x00}, &pa, &t), "refused");
    CHECK_NEAR(pa, 0, 2);
    CHECK_NEAR(t, 25, 0.1);
    CHECK(!nozzle_parse((uint8_t[]){0xA0, 0, 0x60, 0}, &pa, &t) && !nozzle_parse((uint8_t[]){0xFF, 0xFF, 0xFF, 0xFF}, &pa, &t) &&
          !nozzle_parse((uint8_t[]){0, 0, 0, 0}, &pa, &t), "bad readings taken");
    CHECK_NEAR(air_density(101325, 25, 0), 1.184, 0.001);
    CHECK_NEAR(air_density(101325, 25, 100), 1.170, 0.001);
    CHECK_NEAR(nozzle_speed(3789, 1.184f, 1), 80, 0.05);

    /* what is kept: every place in the page, every kind of cut */
    uint32_t log[KEEP_RECORDS][2];
    memset(log, 0xFF, sizeof log);
    keep_t k = keep_read((const uint32_t(*)[2])log);
    CHECK(k.must_see_open && !k.locked, "an empty page");
    for (int i = 0; i < 1000; i++) {
        keep_t want = {pick(2), (uint8_t)(pick(4) ? 0 : 17), pick(2)};
        int at = keep_next((const uint32_t(*)[2])log);
        if (at == KEEP_RECORDS) {
            memset(log, 0xFF, sizeof log);
            at = 0;
        }
        keep_t was = keep_read((const uint32_t(*)[2])log);
        keep_record(want, log[at]);
        k = keep_read((const uint32_t(*)[2])log);
        CHECK(k.must_see_open == want.must_see_open && k.locked == want.locked && k.empty == want.empty, "read back wrong");
        uint32_t whole = log[at][1];
        log[at][1] = 0xFFFFFFFF; /* the power went away in between */
        k = keep_read((const uint32_t(*)[2])log);
        CHECK(k.must_see_open && k.locked == was.locked, "a cut record");
        log[at][1] = whole;
    }

    /* settings */
    settings_t c, d;
    settings_defaults(&c);
    CHECK(sizeof c <= 2048, "%u bytes", (unsigned)sizeof c);
    settings_seal(&c);
    CHECK(settings_load(&d, &c), "defaults refused");
    for (int i = 0; i < setting_count; i++) {
        CHECK(!setting_set(&c, &setting_list[i], setting_get(&c, &setting_list[i])), "%s: its default is refused", setting_list[i].name);
        CHECK(setting_set(&c, &setting_list[i], setting_list[i].max + 1) && setting_set(&c, &setting_list[i], NAN), "%s", setting_list[i].name);
    }
    c.lasers.limit_ma[GREEN] = 200;
    settings_seal(&c);
    CHECK(!settings_load(&d, &c) && d.lasers.limit_ma[GREEN] == 120, "a limit above the board's was taken");
    settings_defaults(&c);
    c.lasers.points[RED] = 40;
    settings_seal(&c);
    CHECK(!settings_load(&d, &c), "too many points were taken");
    settings_seal(&c);
    ((uint8_t *)&c)[9] ^= 4;
    CHECK(!settings_load(&d, &c), "damaged settings were taken");
}

static void first_start(void)
{
    fresh(1);
    run(200);
    CHECK(told("none stored"), "%s", b.log);
    CHECK(board_kept().must_see_open, "a new board must see the cover open");
    ok("start");
    CHECK(until("must be seen open first", 60000), "%s", b.log);
    run(200);
    CHECK(!b.pump_on && b.air.state & STATE_FAULT && !b.warn_led, "%s", b.log);
    refused("laser store", "needs the lasers on");
    refused("save now", "help");
    refused("set nothing 3", "get");
    refused("set speed 200", "out of range");
    refused("set green_ma 10", "too little");
    refused("set violet_ma 270", "limit");
    refused("time 5", "date");
    refused("laser test 60 60 60", "resistors");
    refused("laser focus 60", "help");
}

static void whole_day(void)
{
    fresh(1);
    run(200);
    set_up();
    ok("start");
    CHECK(until("\"counting\"", 60000), "%s", b.log);
    printf("counting after %.1f s. Pump %.2f V\n", b.ms / 1e3, b.pump_v);
    run(1000);
    CHECK(b.trig && b.counting_led && !b.warn_led, "not counting");
    CHECK(b.air.measuring, "the counter wasn't told");
    CHECK_NEAR(b.air.speed, 1, 0.02);
    CHECK_NEAR(b.air.sample_cm3_s, 2.1, 0.2);
    CHECK_NEAR(b.air.temp_c, 24, 0.1);
    CHECK_NEAR(b.air.humidity, 55, 0.1);
    CHECK_NEAR(b.air.inside_c, 32, 1.5);
    CHECK(b.air.fan_rpm > 3000 && b.air.fan_rpm < 8000, "fan %.0f", b.air.fan_rpm);
    CHECK_NEAR(b.air.violet_v, 161.1, 2);
    CHECK(b.air.flags == AIR_NOT_CALIBRATED, "flags %u", (unsigned)b.air.flags);
    CHECK(b.air.unix_s > 1800000000, "time %u", (unsigned)b.air.unix_s);
    uint32_t dark = 0, all = 0;
    float low = 999, high = 0;
    uint32_t airs = b.airs;
    for (int i = 0; i < 600000; i++) {
        b.clogged = 1 + (float)i / 600000 * 0.35f;
        b.inside_c = 32 + (float)i / 600000 * 8;
        step();
        dark += !b.trig;
        all++;
        low = fminf(low, b.air_speed);
        high = fmaxf(high, b.air_speed);
    }
    printf("ten minutes: air speed %.1f to %.1f m/s, pump %.2f V, not counting %.1f%% of the time\n", low, high, b.pump_v, 100.0 * dark / all);
    CHECK(low > 78.5f && high < 81.5f, "speed not held");
    CHECK(dark < all / 20, "too much time lost");
    CHECK_NEAR(b.airs - airs, 6000, 10);
    CHECK(b.lit > 300, "%s", b.log);
    say("status");
    CHECK(until("\"state\":\"counting\"", 100), "%s", b.log);
    printf("%s", b.log);
    refused("set speed 70", "stop first");
    refused("save", "stop first");
    refused("laser on 60 60 90", "measuring");
    ok("stop");
    run(100);
    CHECK(b.lit < 3 && !b.pump_on && !b.trig, "still on");
    say("get");
    CHECK(until("\"violet_trap_v\"", 100), "%s", b.log);
    printf("%s", b.log);
    /* a power cut: the settings stay, and nothing starts by itself */
    power_up();
    run(20000);
    CHECK(b.lit < 3 && !b.pump_on, "started by itself");
    ok("start");
    CHECK(until("\"counting\"", 60000), "%s", b.log);
    CHECK(b.flash_while_on == 0, "flash written with the lasers on");
    CHECK(b.resets == 0, "the counter was reset %u times", (unsigned)b.resets);
}

static void begin(uint64_t seed)
{
    static uint8_t settings[2048];
    static uint32_t keep[KEEP_RECORDS][2];
    static bool have;
    if (!have) {
        fresh(77);
        run(200);
        set_up();
        memcpy(settings, b.settings, sizeof settings);
        memcpy(keep, b.keep, sizeof keep);
        have = true;
    }
    fresh(seed);
    memcpy(b.settings, settings, sizeof settings);
    memcpy(b.keep, keep, sizeof keep);
    power_up();
    run(2500);
    ok("start");
    CHECK(until("\"counting\"", 60000), "%s", b.log);
    run(3000);
    clear();
}

static void stops(const char *what, const char *why, int within)
{
    uint32_t t = b.ms;
    while (b.lit > 3 && b.ms - t < 70000)
        step();
    uint32_t took = b.ms - t;
    run(300);
    printf("%-36s lasers off after %5u ms, pump %s\n", what, (unsigned)took, b.pump_on ? "ON" : "off");
    CHECK(told(why), "%s: %s", what, b.log);
    CHECK((int)took <= within, "%s: %u ms", what, (unsigned)took);
    CHECK(b.lit < 3 && !b.pump_on && (b.counter_dead || b.air.state & STATE_FAULT) && !b.warn_led, "%s: not everything is off", what);
    run(20000);
    CHECK(b.lit < 3 && !b.pump_on, "%s: it came back", what);
}

static void cover_open(void)
{
    begin(1);
    cover(true);
    stops("cover opened", "cover opened", 70);
    cover(false);
    ok("start"); /* a new command is enough once both switches were seen open */
    CHECK(until("\"counting\"", 60000), "%s", b.log);
    /* opened and closed again while the pump gets up to speed */
    begin(1);
    ok("stop");
    run(5000);
    ok("start");
    run(1500);
    cover(true);
    run(700);
    cover(false);
    run(60000);
    CHECK(told("was opened") && b.lit < 3 && !b.pump_on, "the start went on: %s", b.log);
    begin(1);
    plant.open1 = true; /* only one opens: the other may be stuck */
    stops("one switch opened", "cover opened", 70);
    plant.open1 = false;
    run(1000);
    say("start");
    CHECK(until("must be seen open first", 30000), "%s", b.log);
    cover(true);
    run(3000);
    cover(false);
    run(700);
    say("start");
    CHECK(until("\"counting\"", 60000), "%s", b.log);
}

static void faults(void)
{
    begin(2); b.pump_stuck = true; stops("pump stuck", "almost no air", 5000);
    refused("set speed 800", "out of range");
    begin(3); b.clogged = 6; stops("filters blocked", "blocked, leaking or full", 40000);
    begin(4); b.no_nozzle = true; stops("nozzle sensor silent", "pressure sensor", 1500);
    begin(5); b.pump_broken = true; stops("pump supply broken", "", 5000);
    begin(6); b.bias_broken = true; stops("violet sensor supply 10 V off", "violet sensor's supply", 7000);
    CHECK(!b.bias_on, "still on");
    begin(7); b.inside_c = 52; stops("52 C inside", "too hot", 1500);
    begin(8); plant.fault = F_TRAP_GONE; stops("trap photodiode fell off", "trap", 100);
    begin(9); b.counter_dead = true; stops("counter silent", "", 400);
    CHECK(b.resets >= 1 && b.resets < 5, "%u resets", (unsigned)b.resets);
    b.reset_revives = true;
    run(90000);
    CHECK(!b.counter_dead, "never came back");
    uint32_t r = b.resets;
    run(60000);
    CHECK(b.resets == r, "reset again");
    ok("start");
    CHECK(until("\"counting\"", 60000), "%s", b.log);

    /* only warnings */
    begin(10);
    b.no_flow = b.no_weather = true;
    b.clock_set = false;
    run(3000);
    CHECK(b.trig && b.lit > 300, "%s", b.log);
    uint32_t want = AIR_NO_FLOW | AIR_NO_WEATHER | AIR_CLOCK_UNSET | AIR_NOT_CALIBRATED;
    CHECK((b.air.flags & ~(uint32_t)AIR_SPEED_OFF) == want && isnan(b.air.sample_cm3_s), "flags %u", (unsigned)b.air.flags);
}

/* The supply sags, for a moment or for good, fast or slowly */
static void supply(void)
{
    static const float to[] = {11.2f, 10.8f, 10.4f, 10.1f, 9.6f, 8, 0};
    for (int i = 0; i < 7; i++)
        for (int slow = 0; slow < 2; slow++) {
            begin((uint64_t)(20 + i));
            int n = slow ? 3000 : 30;
            for (int k = 0; k < n; k++) {
                plant.input_v = 14.4f + (to[i] - 14.4f) * (float)k / (float)n;
                step();
            }
            plant.input_v = to[i];
            run(3000);
            if (to[i] > 10.6f) {
                CHECK(b.lit > 300 && !b.closes, "%.1f V: went off: %s", to[i], b.log);
                continue;
            }
            CHECK(b.lit < 3 && !b.pump_on && !b.bias_on && b.closes == 1, "%.1f V: lit %.0f pump %d closes %u", to[i], b.lit, b.pump_on,
                  (unsigned)b.closes);
            CHECK(told("supply voltage low") || told("below 10.5 V"), "%s", b.log);
            if (to[i] > 0)
                refused("start", "supply voltage low");
            plant.input_v = 14.4f;
            run(20000);
            CHECK(b.lit < 3 && !b.pump_on, "%.1f V: it came back by itself", to[i]);
            CHECK(!board_kept().locked, "locked by a sagging supply: %s", lasers_why_text((lasers_why_t)board_kept().locked));
            ok("start");
            CHECK(until("\"counting\"", 60000), "%s", b.log);
        }
}

/* Locks and the cover are remembered, also when the flash fails at first */
#define FAN_AGAIN 600000
static void fan(void)
{
    begin(50);
    CHECK_NEAR(b.fan, 0.4f, 0.02);
    b.pump_c = 48.5f;
    run(1000);
    CHECK_NEAR(b.fan, 1, 0.001);
    b.pump_c = 41.5f;
    run(1000);
    CHECK_NEAR(b.fan, 0.7f, 0.02);
    b.fan_stuck = true;
    stops("fan blocked", "fan does not turn", 6000);
    ok("start"); /* still blocked: the lasers never come on */
    for (int i = 0; i < 20000 && !told("fan does not turn"); i++) {
        step();
        CHECK(b.lit < 3, "lasers on without a fan");
    }
    run(300);
    CHECK(told("fan does not turn") && !b.pump_on, "on without a fan: %s", b.log);
    b.fan_stuck = false;
    b.pump_c = 30;
    ok("start");
    CHECK(until("\"counting\"", 60000), "%s", b.log);
    ok("stop");
    run(5000);
    CHECK_NEAR(b.fan, 0.4f, 0.02); /* for the charger */
    b.fan_stuck = true;
    run(6000);
    CHECK(!charger_may() && told("charging stopped") && !(b.air.state & STATE_CHARGING), "charges without a fan: %s", b.log);
    clear();
    run(FAN_AGAIN + 8000);
    CHECK(!charger_may() && told("charging stopped"), "didn't try again");
    b.fan_stuck = false;
    run(FAN_AGAIN + 3000);
    CHECK(charger_may() && b.air.state & STATE_CHARGING, "never charges again");
    charger.external = false;
    run(5000);
    CHECK(b.fan == 0, "the fan stays on in a cool instrument");
    begin(53);
    b.fan_stuck = true;
    stops("fan blocked while charging", "fan does not turn", 6000);
    run(1500);
    CHECK(!charger_may(), "goes on charging");
    begin(51);
    b.pump_c = 56;
    stops("pump at 56 C", "pump is too hot", 1500);
    begin(52);
    b.no_pump_temp = true;
    run(3000);
    CHECK(b.trig && b.air.flags & AIR_NO_PUMP_TEMP && b.fan == 0.4f, "%s", b.log);
    sim_wire.fitted = false;
    run(5000);
    CHECK(b.trig && b.air.flags & AIR_NO_OUTSIDE && !(b.air.flags & AIR_NO_WEATHER) && isnan(b.air.temp_c) && b.air.pressure_pa > 0,
          "flags %u", (unsigned)b.air.flags);
}

static void battery(void)
{
    for (float v = 2.5f; v < 4.3f; v += 0.001f)
        CHECK(battery_charge(v + 0.001f) >= battery_charge(v), "charge falls at %.3f V", v);
    begin(60);
    run(5000);
    CHECK(b.air.state & STATE_EXTERNAL && b.air.state & STATE_CHARGING && isnan(b.air.minutes), "state %u", (unsigned)b.air.state);
    charger.external = false;
    charger.amps = -1.6f;
    charger.volts = 14.8f;
    run(120000);
    CHECK(!(b.air.state & (STATE_EXTERNAL | STATE_CHARGING)), "state %u", (unsigned)b.air.state);
    printf("14.8 V at 1.6 A: %.0f%%, %.0f minutes\n", b.air.battery, b.air.minutes);
    CHECK(b.air.battery > 40 && b.air.battery < 65 && b.air.minutes > 70 && b.air.minutes < 130, "%.0f%% %.0f min", b.air.battery, b.air.minutes);
    CHECK(charger.watchdog_ms < 3000, "its watchdog runs out");
    CHECK(charger.others == 0, "a setting of the charger was changed");
    charger.volts = 12.7f;
    run(120000);
    CHECK(b.trig && b.air.flags & AIR_BATTERY_LOW && told("plug in the supply"), "%s", b.log);
    clear();
    charger.volts = 11.9f;
    uint32_t t = b.ms;
    stops("battery empty", "battery empty", 6000);
    CHECK(b.closes == 1 && b.ms - t < 30000, "the file wasn't closed");
    refused("start", "battery empty");
    CHECK(b.lit < 3, "on");
    /* It may not start by itself afterwards, until someone pressed the button */
    begin(61);
    ok("stop");
    run(1000);
    ok("time 1800000000");
    ok("set autostart 1");
    ok("save");
    charger.external = false;
    charger.volts = 11.5f;
    run(8000);
    CHECK(board_kept().empty, "not remembered");
    charger_reset();
    power_up();
    run(60000);
    CHECK(b.lit < 3 && !b.pump_on, "started by itself after the battery was empty");
    press();
    run(500);
    CHECK(!board_kept().empty, "the button did not clear it");
    b.auto_may = true;
    power_up();
    CHECK(until("\"counting\"", 60000), "%s", b.log);
    /* the charger doesn't answer, or its settings were lost */
    begin(62);
    charger.fitted = false;
    run(8000);
    CHECK(b.trig && isnan(b.air.battery), "%.0f", b.air.battery);
    charger_reset();
    run(5000);
    CHECK(b.air.battery > 0, "not found again");
}

/* No command starts the lasers without the button */
static void button(void)
{
    begin(70);
    ok("stop");
    run(1000);
    CHECK(b.air.state & STATE_PERMIT, "a stop by command took the permission");
    press();
    CHECK(!(b.air.state & STATE_PERMIT), "a second press");
    static const char *const starts[] = {"start", "aim green blank", "laser on 60 65 90", "laser focus green 60", "laser test 60 60 60 resistors"};
    for (int i = 0; i < 5; i++) {
        say_only(starts[i]);
        CHECK(until("press button 1", 200), "%s: %s", starts[i], b.log);
        run(15000);
        CHECK(b.lit < 3 && !b.pump_on, "%s without the button", starts[i]);
    }
    /* long after the press: it warns for 10 s */
    press();
    run(60000);
    say_only("start");
    CHECK(until("\"starting\"", 200), "%s", b.log);
    run(9500);
    CHECK(b.lit < 3 && !b.pump_on && b.air.starts_in_s > 0 && b.air.starts_in_s < 1 && b.warn_led, "no warning: %.1f", b.air.starts_in_s);
    for (int i = 0; i < 20000 && b.lit < 3; i++) {
        step();
        CHECK(b.warn_led || b.lit >= 3, "the lamps stopped blinking before the light came");
    }
    CHECK(until("\"counting\"", 60000), "%s", b.log);
    CHECK(b.air.starts_in_s == 0, "still warning");
    /* `forbid` ends a start under way, and one that is done */
    for (int i = 0; i < 3; i++) {
        static const int wait[] = {0, 1500, 12000};
        ok("stop");
        run(3000);
        say(i == 1 ? "laser on 60 65 90" : "start");
        run(wait[i]);
        say_only("forbid");
        run(300);
        CHECK(b.lit < 3 && !(b.air.state & (STATE_PERMIT | STATE_BUSY)), "%s", b.log);
        run(30000);
        CHECK(b.lit < 3 && !b.pump_on, "light after forbid: %s", b.log);
    }
    press();
    /* stopping and taking back during the warning */
    ok("stop");
    run(3000);
    say_only("start");
    run(3000);
    say_only("stop");
    run(20000);
    CHECK(b.lit < 3 && !b.pump_on, "a stop during the warning");
    say_only("start");
    run(3000);
    press();
    run(20000);
    CHECK(b.lit < 3 && !b.pump_on && !(b.air.state & STATE_PERMIT), "a press during the warning");
    /* a press while it measures stops it */
    begin(71);
    clear();
    press();
    CHECK(b.lit < 3 && !b.pump_on && !b.warn_led && !(b.air.state & STATE_PERMIT), "a press does not stop it");
    /* the cover ends the permission, also with the lasers off */
    press();
    CHECK(b.air.state & STATE_PERMIT, "no permission");
    cover(true);
    run(500);
    cover(false);
    run(500);
    CHECK(!(b.air.state & STATE_PERMIT), "the cover was open");
    /* a fault does, and a restart */
    begin(72);
    b.pump_stuck = true;
    run(6000);
    say_only("start");
    CHECK(until("press button 1", 200), "after a fault: %s", b.log);
    press();
    power_up();
    run(2500);
    say_only("start");
    CHECK(until("press button 1", 200), "after a restart: %s", b.log);
    /* a button that hangs, from the start or bouncing */
    b.button = true;
    power_up();
    run(20000);
    CHECK(!(b.air.state & STATE_PERMIT), "a stuck button gave permission");
    b.button = false;
    run(500);
    for (int i = 0; i < 200; i++) {
        b.button = i & 1;
        run(10);
    }
    CHECK(!(b.air.state & STATE_PERMIT), "noise gave permission");
}

static void remembered(void)
{
    begin(30);
    plant.fault = F_CURRENT_UP;
    plant.at = RED;
    run(3000);
    CHECK(told("red laser: current does not match") && b.lit < 3, "%s", b.log);
    CHECK(board_kept().locked, "the lock wasn't stored");
    plant.fault = F_NONE;
    power_up();
    run(3000);
    refused("start", "locked by a fault");
    ok("laser unlock");
    run(500);
    CHECK(!board_kept().locked && board_kept().must_see_open, "not unlocked");
    cover(true);
    run(3000);
    cover(false);
    run(1000);
    ok("start");
    CHECK(until("\"counting\"", 60000), "%s", b.log);
    b.flash_bad = true;
    plant.open1 = true;
    run(3000);
    CHECK(told("could not store"), "%s", b.log);
    b.flash_bad = false;
    run(3000);
    CHECK(board_kept().must_see_open, "not stored in the end");
    plant.open1 = false;
    power_up();
    run(3000);
    say("start");
    CHECK(until("must be seen open first", 60000), "%s", b.log);
}

/* With autostart it measures after a power-up, without a command, and only then. */
static void autostart(void)
{
    fresh(8);
    run(200);
    refused("set autostart 1", "needs the stored light");
    set_up();
    ok("laser forget red");
    refused("set autostart 1", "needs the stored light");
    begin(31);
    ok("stop");
    run(3000);
    ok("time 1800000000");
    ok("set autostart 1");
    ok("save");
    b.auto_may = true;
    run(20000);
    CHECK(b.lit < 3 && !b.pump_on, "started without a power-up");
    power_up();
    run(500);
    for (int i = 0; i < 1850 && b.lit < 3; i++) { /* the lamps outside blink, from the start until the light comes */
        CHECK(b.warn_led && (i > 930 || !b.pump_on), "no blinking %d ms after the power came", 500 + 10 * i);
        run(10);
    }
    CHECK(until("\"counting\"", 60000), "%s", b.log);
    run(300);
    CHECK(b.air.measuring && b.air.interval_s == 10 && b.air.raw == 100, "not passed on");
    for (int i = 0; i < 4; i++) { /* the supply comes and goes */
        power_up_after(i ? 0 : 59);
        run(i < 3 ? 400 : 60000);
        CHECK(b.lit < 3 && !b.pump_on, "started by itself with a supply that comes and goes");
    }
    CHECK(told("less than a minute"), "%s", b.log);
    charger.external = false;
    charger.volts = 12.4f;
    power_up();
    run(60000);
    CHECK(b.lit < 3 && !b.pump_on && told("battery low"), "started with a weak battery: %s", b.log);
    charger.fitted = false;
    power_up();
    run(60000);
    CHECK(b.lit < 3 && !b.pump_on && told("does not answer"), "started without knowing the battery: %s", b.log);
    charger_reset();
    b.clock_set = false;
    power_up();
    run(60000);
    CHECK(b.lit < 3 && !b.pump_on && told("needs the clock"), "started without a clock: %s", b.log);
    ok("time 1800000000");
    b.watchdog = true; /* restarted because it hung */
    power_up();
    run(60000);
    CHECK(b.lit < 3 && !b.pump_on, "started after a restart that was no power-up");
    b.watchdog = false;
    power_up(); /* stopped before it began */
    run(3000);
    ok("stop");
    run(60000);
    CHECK(b.lit < 3 && !b.pump_on, "started after a stop");
    plant.open1 = true; /* an open cover */
    power_up();
    CHECK(until("lasers off", 60000) || until("stopped", 1000), "%s", b.log);
    run(200);
    CHECK(b.lit < 3 && b.air.state & STATE_FAULT, "%s", b.log);
    plant.open1 = false;
    run(60000);
    CHECK(b.lit < 3 && !b.pump_on, "came on when the cover closed");
}

/* Commands and faults in any order for a few hours */
static void random_part(void)
{
    static const char *const lines[] = {
        "start", "start", "start", "stop", "status", "get", "laser on 60 65 90", "laser on 0 0 90", "laser off", "laser store",
        "laser stray store", "laser stray clear", "laser forget red", "laser limit green 110", "laser limit violet 999", "laser unlock",
        "laser unlock", "laser focus green 60", "laser test 60 60 60 resistors", "pump on", "pump off", "set speed 82", "set green_ma 80",
        "set speed x", "save", "time 1800000000", "defaults", "", "laser", "set", "laser on a b c", "help", "laser focus",
        "aim green blank", "aim red blank", "aim violet blank", "aim green height", "aim red centre", "aim end", "flow test", "forbid"};
    begin(40);
    b.any_order = true;
    uint32_t counted = 0, lit = 0, hours = 0;
    for (int i = 0; i < 3000; i++) {
        say(lines[pick((int)(sizeof lines / sizeof *lines))]);
        int n = pick(3) ? pick(3000) : pick(30000);
        if (!pick(6)) {
            cover(true);
            run(pick(4000));
            cover(false);
        }
        if (!pick(12)) {
            plant.fault = (fault_t)pick(F_COUNT);
            plant.at = pick(LASERS);
        } else if (!pick(3)) {
            plant.fault = F_NONE;
        }
        if (!pick(15))
            b.pump_stuck = pick(2);
        if (!pick(15))
            b.counter_dead = pick(2);
        if (!pick(15))
            b.fan_stuck = pick(2);
        if (!pick(20))
            charger.fitted = pick(4);
        if (!pick(30))
            charger.external = pick(2), charger.volts = 11 + 5 * noise();
        if (!pick(8))
            press();
        if (!pick(40))
            power_up();
        if (!pick(25)) { /* repaired and set up again */
            hours += b.ms;
            begin((uint64_t)i);
            b.any_order = true;
        }
        while (n-- > 0) {
            step();
            counted += b.trig;
            lit += b.lit > 3;
        }
    }
    printf("%.1f hours, lasers on for %.1f, counting for %.1f\n", (hours + b.ms) / 3.6e6, lit / 3.6e6, counted / 3.6e6);
    CHECK(counted > 600000, "too little happened");
    CHECK(b.flash_while_on == 0, "flash written %u times with the lasers on", (unsigned)b.flash_while_on);
    CHECK(b.erases < 20, "%d erases", b.erases);
}

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*run)(void); } list[] = {
        {"parts", parts}, {"first_start", first_start}, {"whole_day", whole_day}, {"cover_open", cover_open}, {"faults", faults},
        {"supply", supply}, {"fan", fan}, {"battery", battery}, {"button", button}, {"remembered", remembered}, {"autostart", autostart}, {"guide", guide}, {"random", random_part}};
    int ran = 0;
    for (unsigned i = 0; i < sizeof list / sizeof *list; i++)
        if (argc < 2 || !strcmp(argv[1], list[i].name)) {
            printf("-- %s\n", list[i].name);
            list[i].run();
            ran++;
        }
    CHECK(ran, "no such part");
    return CHECKS_DONE();
}

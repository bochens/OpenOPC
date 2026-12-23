/* Nano's laser control on the simulated board: every way to turn it on, and
 * every fault that must turn it off. */
#include "check.h"
#include "instrument.h"
#include "sim_board.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

int checks_failed;

/* Rules that must hold in every millisecond of every test. */
static struct {
    float most_mw;          /* 0: not checked */
    float limit_ma;
    int over_ms, open_ms, bright_ms;
    bool may_start;         /* a command was given since the last stop */
    bool was_on;
} rule;

static void watch(void)
{
    bool open = !(sim.sw1 && sim.sw2 && sim.loop), high = sim.line == LINE_HIGH;
    rule.open_ms = open && high ? rule.open_ms + 1 : 0;
    CHECK(rule.open_ms < 60, "enable stayed high for %d ms with a switch open", rule.open_ms);
    CHECK(!(sim.set_connected && !high), "setting without enable");
    rule.over_ms = sim.current_ma > rule.limit_ma + 2 ? rule.over_ms + 1 : 0;
    CHECK(rule.over_ms < 5, "%.1f mA for %d ms", (double)sim.current_ma, rule.over_ms);
    rule.bright_ms = rule.most_mw > 0 && sim.mw > rule.most_mw ? rule.bright_ms + 1 : 0;
    CHECK(rule.bright_ms < 10, "%.1f mW for %d ms", (double)sim.mw, rule.bright_ms);
    if (high && !rule.was_on)
        CHECK(rule.may_start, "turned on without a command");
    if (rule.was_on && !high)
        rule.may_start = false; /* from here on it needs a new command */
    rule.was_on = high;
}

static void command(const char *t)
{
    if (!strncmp(t, "laser on", 8) || !strncmp(t, "laser focus", 11) || !strncmp(t, "laser setup", 11) ||
        !strncmp(t, "laser test", 10) || !strcmp(t, "start"))
        rule.may_start = true;
    sim_command(t);
}

/* A new board, its lid opened once, R36 fitted and told to the firmware */
static void fresh(void)
{
    memset(&rule, 0, sizeof rule);
    rule.limit_ma = 31;
    rule.most_mw = 7;
    sim_blank();
    sim_reset(1);
    sim.quiet_signal = true;
    sim_run(200);
    sim_lift_lid();
    command("set laser_ohm 1083");
}

static bool lit(void) { return sim.current_ma > 1; }

static void run_until(const char *text, int ms)
{
    while (!sim_saw(text) && ms-- > 0)
        sim_run(1);
    CHECK(sim_saw(text), "expected \"%s\" in: %.600s", text, sim_log);
}

/* What the builder does: find the light, store it, save. */
static void store_light(void)
{
    char c[40];
    sim_clear();
    command("laser setup 20");
    run_until("\"laser on\"", 9000);
    for (int ma = 21; ma < 31; ma++) {
        sim_clear();
        command("status");
        if (sim_value("laser_threshold_ma") > 0)
            break;
        snprintf(c, sizeof c, "laser setup %d", ma);
        sim_clear();
        command(c);
        run_until("\"laser on\"", 9000);
    }
    snprintf(c, sizeof c, "laser setup %.2f", sim_value("laser_threshold_ma") + 5);
    sim_clear();
    command(c);
    run_until("\"laser on\"", 9000);
    sim_run(6000);
    sim_clear();
    command("laser store");
    CHECK(sim_saw("\"ok\""), "%s", sim_log);
    command("laser off");
    sim_run(20);
    command("save");
}

static void on(void)
{
    sim_clear();
    command("laser on");
    run_until("\"laser on\"", 12000);
    sim_run(1500);
}

static void ready(void)
{
    fresh();
    store_light();
    on();
}

static void expect_off(const char *why, int within_ms)
{
    int i = 0;
    while (sim.line == LINE_HIGH && i++ < within_ms)
        sim_run(1);
    CHECK(sim.line != LINE_HIGH, "still on after %d ms", within_ms);
    sim_run(20);
    CHECK(sim_saw(why), "expected \"%s\" in: %.600s", why, sim_log);
    sim_run(3000);
    CHECK(sim.line != LINE_HIGH && !lit(), "came back on after: %s", why);
}

static void refused(const char *cmd, const char *why)
{
    sim_clear();
    int before = sim.light_ms;
    command(cmd);
    sim_run(9000);
    CHECK(sim_saw(why), "%s: expected \"%s\" in: %.600s", cmd, why, sim_log);
    CHECK(sim.line != LINE_HIGH && sim.light_ms == before, "%s: gave light", cmd);
}

static void starting(void)
{
    fresh();
    sim_run(5000);
    CHECK(sim.light_ms == 0, "on at power-up");
    refused("laser on", "no light stored");
    refused("start", "no light stored");
    store_light();
    int before = sim.light_ms;
    CHECK(before > 0, "no light while storing");
    /* the program restarts: settings are kept, and the laser stays off */
    sim_reset(2);
    sim_run(3000);
    CHECK(sim.light_ms == 0, "on after a restart");
    on();
    CHECK_NEAR(sim.mw, 5, 0.3);
    command("laser off");
    CHECK(sim.line == LINE_LOW, "off is not immediate");
    sim_run(2);
    CHECK(!lit(), "still lit");
}

static void lid(void)
{
    /* each switch and the loop, at each stage of starting */
    static const int when[] = {10, 280, 303, 310, 340, 700, 2000, 4500, 9000};
    for (int s = 0; s < 3; s++)
        for (int k = 0; k < 9; k++) {
            fresh();
            store_light();
            bool *sw = s == 0 ? &sim.sw1 : s == 1 ? &sim.sw2 : &sim.loop;
            sim_clear();
            command("laser on");
            sim_run(when[k]);
            *sw = false;
            sim_run(1);
            CHECK(!lit(), "lit with switch %d open", s);
            sim_run(400);
            CHECK(sim.line != LINE_HIGH, "enable still high, switch %d, %d ms", s, when[k]);
            *sw = true;
            sim_run(5000);
            CHECK(!lit(), "closing it restarted the laser");
            CHECK(sim_saw("laser off"), "no message, switch %d, %d ms", s, when[k]);
        }
    /* A bounce shorter than the tick must stop it too. */
    ready();
    sim.sw1 = false;
    sim_run(1);
    sim.sw1 = true;
    expect_off("lid or loop opened", 1);
    ready();
    sim.sw1 = sim.sw2 = false;
    sim_run(100);
    refused("laser on", "lid is open");
    sim.sw1 = sim.sw2 = true;
    sim_run(100);
    sim.loop = false;
    refused("laser on", "loop on pins 7 and 8 is open");
}

/* The host's door may open as often as it likes. */
static void loop_is_free(void)
{
    ready();
    int stores = sim.cover_stores;
    for (int i = 0; i < 5; i++) {
        sim.loop = false;
        expect_off("lid or loop opened", 1);
        sim.loop = true;
        sim_run(100);
        on();
    }
    CHECK(sim.cover_stores == stores, "the loop was taken for the lid");
}

static void stuck_switch(void)
{
    for (int s = 0; s < 2; s++) {
        bool *good = s ? &sim.sw1 : &sim.sw2;
        /* One switch stays closed when the lid opens. */
        ready();
        *good = false;
        expect_off("lid or loop opened", 1);
        *good = true;
        sim_run(200);
        refused("laser on", "a switch is stuck");
        /* neither a reset nor another half opening may clear that */
        sim_reset(3);
        sim.quiet_signal = true;
        sim_run(500);
        refused("laser on", "a switch is stuck");
        *good = false;
        sim_run(300);
        *good = true;
        sim_run(300);
        refused("laser on", "a switch is stuck");
        /* repaired: one full opening does */
        sim_lift_lid();
        on();
        CHECK(sim.mw > 4, "no light after the repair");
    }
    /* first one switch, much later the other, in one opening: both work */
    ready();
    sim.sw1 = false;
    sim_run(2000);
    sim.sw2 = false;
    sim_run(2000);
    sim.sw1 = sim.sw2 = true;
    sim_run(200);
    on();
    /* also with the laser off, and with the loop open */
    command("laser off");
    sim.loop = false;
    sim_run(100);
    sim.sw2 = false;
    sim_run(300);
    sim.sw2 = true;
    sim_run(200);
    sim.loop = true;
    refused("laser on", "a switch is stuck");
}

static void new_board(void)
{
    memset(&rule, 0, sizeof rule);
    rule.limit_ma = 31;
    rule.most_mw = 7;
    sim_blank();
    sim_reset(1);
    sim.quiet_signal = true;
    sim_run(300);
    refused("laser setup 20", "a switch is stuck");
    sim_lift_lid();
    command("set laser_ohm 1083");
    command("save");
    command("laser setup 10");
    sim_run(5000);
    CHECK(lit(), "%s", sim_log);
    command("laser off");
    /* an ordinary power-up needs no opening */
    sim_reset(2);
    sim.quiet_signal = true;
    sim_run(300);
    command("laser setup 10");
    sim_run(5000);
    CHECK(lit(), "%s", sim_log);
    /* flash that can't be written keeps the laser off */
    for (int trouble = 1; trouble <= 2; trouble++) {
        ready();
        command("laser off");
        sim.flash_trouble = trouble;
        sim_clear();
        sim.sw1 = false;
        sim_run(300);
        CHECK(sim_saw("memory fault"), "%s", sim_log);
        sim.sw1 = true;
        sim_run(200);
        refused("laser on", "a switch is stuck");
        sim.flash_trouble = 0;
        sim_run(2000); /* now it is written: a switch may be stuck */
        sim.flash_trouble = trouble;
        sim_lift_lid();
        refused("laser on", "a switch is stuck");
        sim.flash_trouble = 0;
        sim_run(2000);
        on();
        CHECK(!sim.lit_store, "wrote flash with the laser on");
    }
}

/* Wires and parts that are broken before the start */
static void lines(void)
{
    ready();
    command("laser off");
    sim_run(100);
    sim.u8_stuck = true;
    refused("laser on", "stays on while it is disabled");
    sim.u8_stuck = false;
    sim.no_supply = true;
    refused("laser on", "no 5 V for the laser");
    sim.no_supply = false;
    sim.ok_line = 1;
    refused("laser on", "wiring fault");
    sim.ok_line = 0;
    refused("laser on", "is open");
    sim.ok_line = -1;
    sim.mid_line = 0;
    refused("laser on", "wiring fault");
    sim.mid_line = 1;
    refused("laser on", "is open");
    sim.mid_line = -1;
    sim_lift_lid();
    sim.mid2_line = 0;
    refused("laser on", "wiring fault");
    sim.mid2_line = 1;
    refused("laser on", "wiring fault");
    sim.mid2_line = -1;
    sim_run(200);
    on();
    CHECK_NEAR(sim.mw, 5, 0.3);
}

static void current(void)
{
    ready();
    sim.imon_error = 1.3f;
    expect_off("current does not match", 60);
    sim.imon_error = 1;
    on();
    sim.load = LOAD_NOTHING; /* "near zero while on" */
    expect_off("far too little light", 60);
    refused("laser on", "current does not match");
    sim.load = LOAD_LASER;
    on();
    rule.limit_ma = 60;
    rule.most_mw = 0;
    sim.current_error = 1.8f;
    int t = 0;
    while (sim.line == LINE_HIGH && t < 200)
        sim_run(1), t++;
    CHECK(t <= 10, "%d ms at too much current", t);
    sim.current_error = 1;
    /* other resistors than the firmware was told */
    for (int i = 0; i < 2; i++) {
        fresh();
        sim.ohm = i ? 1500 : 1083;
        command(i ? "set laser_ohm 1083" : "set laser_ohm 1500");
        refused("laser setup 20", "current does not match");
    }
    /* less resistance than is allowed: the diode's own checks remain */
    fresh();
    command("set laser_ohm 900");
    CHECK(sim_saw("out of range"), "%s", sim_log);
}

static void limits(void)
{
    fresh();
    refused("laser setup 31.5", "above the current limit");
    refused("laser setup 4", "at least 5 mA");
    refused("laser setup nan", "plain numbers");
    refused("laser setup 22mA", "plain numbers");
    command("set laser_ohm 1500");
    refused("laser setup 22.5", "above the current limit");
    command("set laser_ohm 1083");
    /* setup can't go far above the threshold, even if asked to */
    static const float th[] = {12, 16, 18.5f, 21};
    for (int i = 0; i < 4; i++) {
        fresh();
        sim.threshold_25 = th[i];
        rule.most_mw = 7.7f;
        sim_clear();
        command("laser setup 30");
        sim_run(12000);
        CHECK(sim_saw("too bright"), "threshold %g: %s", (double)th[i], sim_log);
        CHECK(sim.line != LINE_HIGH, "still on");
    }
    /* storing needs the right light */
    fresh();
    command("laser setup 19");
    sim_run(12000);
    sim_clear();
    command("laser store");
    CHECK(sim_saw("no laser light yet"), "%s", sim_log);
    command("laser setup 21.5");
    sim_run(9000);
    sim_clear();
    command("laser store");
    CHECK(sim_saw("choose a current 5 mA above"), "%s", sim_log);
    command("status");
    CHECK_NEAR(sim_value("laser_threshold_ma"), 18.5, 0.3);
    /* and once stored, the limit is 6 mA above it */
    store_light();
    sim_clear();
    command("status");
    CHECK_NEAR(sim_value("laser_limit_ma"), 29.5, 0.4);
    refused("laser setup 30.5", "above the current limit");
    on();
    sim_clear();
    command("status");
    CHECK_NEAR(sim_value("laser_limit_ma"), 25, 0.4);
    command("laser off");
    sim_run(20);
    /* a laser that no resistor suits */
    fresh();
    sim.threshold_25 = 24;
    command("laser setup 29");
    sim_run(12000);
    sim_clear();
    command("laser store");
    CHECK(sim_saw("don't use this laser"), "%s", sim_log);
    /* other resistors: the light must be found again */
    ready();
    command("laser off");
    sim_run(100);
    command("set laser_ohm 1200");
    refused("laser on", "no light stored");
}

/* The point of all this: steady light while the laser warms up. */
static void warmth(void)
{
    ready();
    for (int c = 25; c <= 45; c++) {
        sim.laser_c = (float)c;
        sim_run(4000);
        CHECK(fabsf(sim.mw - 5) < 0.6f, "%d C: %.2f mW", c, (double)sim.mw);
    }
    sim_run(20000);
    CHECK_NEAR(sim.mw, 5, 0.2);
    CHECK(sim.current_ma > 26, "%.1f mA", (double)sim.current_ma);
    /* hotter: the limit is reached, and the light falls */
    for (int c = 46; c <= 58; c++) {
        sim.laser_c = (float)c;
        sim_run(15000);
    }
    sim_clear();
    command("status");
    CHECK(sim_saw("at its limit"), "%s", sim_log);
    CHECK_NEAR(sim_value("light"), sim.mw / 5, 0.05);
    CHECK(sim.mw < 4.7 && sim.mw > 3.8, "%.2f mW", (double)sim.mw);
    sim.laser_c = 61;
    sim_run(1300);
    expect_off("too warm", 1);
    refused("laser on", "too warm");
    /* starting cold: bright enough at less current */
    static const int start[] = {0, 10, 25, 40, 50};
    for (int i = 0; i < 5; i++) {
        sim.laser_c = (float)start[i];
        sim_run(1100);
        on();
        sim_run(10000);
        printf("start at %d C: %.1f mA, %.2f mW\n", start[i], (double)sim.current_ma, (double)sim.mw);
        CHECK(sim.mw < 5.3f && sim.mw > (start[i] < 50 ? 4.7f : 2.5f), "%.2f mW", (double)sim.mw);
        command("laser off");
        sim_run(20);
    }
    /* warm air comes and goes for hours */
    sim.laser_c = 25;
    sim_run(1100);
    on();
    for (int i = 0; i < 600; i++) {
        sim.laser_c = 25 + 10 * sinf((float)i / 40);
        sim_run(1000);
        CHECK(fabsf(sim.mw - 5) < 0.3f, "%.2f mW", (double)sim.mw);
    }
}

/* The laser's own photodiode, or its wiring, tells lies. */
static void misled(void)
{
    static const struct { float factor; const char *why; } start[] = {
        {0, "far too little light"}, {0.5f, "in a new way"}, {0.1f, "far too little light"},
        {2, "in a new way"},
    };
    for (int i = 0; i < 4; i++) {
        ready();
        command("laser off");
        sim_run(100);
        sim.monitor_v_per_mw = 0.32f * start[i].factor;
        rule.most_mw = 11.5f; /* the resistors and the limit: 6 mA above the stored current */
        sim_clear();
        command("laser on");
        sim_run(12000);
        CHECK(sim_saw(start[i].why), "%g: %s", (double)start[i].factor, sim_log);
        CHECK(sim.line != LINE_HIGH, "%g: still on", (double)start[i].factor);
    }
    /* a broken wire is found 3 mA above the threshold, also in a warm room */
    for (int i = 0; i < 3; i++) {
        ready();
        command("laser off");
        sim.monitor_v_per_mw = 0;
        sim.laser_c = (float)(25 + 10 * i);
        sim_run(1100);
        rule.most_mw = 11.5f;
        sim_clear();
        command(i == 2 ? "laser setup 29" : "laser on");
        float top = 0;
        for (int t = 0; t < 12000; t++) {
            sim_run(1);
            top = fmaxf(top, sim.mw);
        }
        printf("no signal at %.0f C: off, reached %.1f mW\n", (double)sim.laser_c, (double)top);
        CHECK(sim_saw("is not connected") && sim.line != LINE_HIGH, "%s", sim_log);
        CHECK(top < 9.5f, "%.1f mW", (double)top);
    }
    /* the same while it runs: off before the current was raised */
    for (int i = 0; i < 4; i++) {
        ready();
        float ma = sim.current_ma;
        sim.monitor_v_per_mw = 0.32f * start[i].factor;
        sim_clear();
        float top = ma;
        for (int t = 0; t < 100; t++) {
            sim_run(1);
            top = fmaxf(top, sim.current_ma);
        }
        CHECK(sim.line != LINE_HIGH, "%g: still on", (double)start[i].factor);
        CHECK(sim_saw("changed suddenly") || sim_saw("too bright") || sim_saw("far too little light"), "%s", sim_log);
        CHECK(top < ma + 0.1f, "went from %.1f to %.1f mA", (double)ma, (double)top);
    }
    /* A reading that fades slowly raises the light, but only by what the spare
     * current gives: the laser is no warmer than before. */
    ready();
    float top = 0;
    for (int i = 0; i < 200 && sim.line == LINE_HIGH; i++) {
        sim.monitor_v_per_mw *= 0.9966f;
        sim_run(1000);
        top = fmaxf(top, sim.mw);
    }
    printf("reading fades by half in 200 s: light rises to %.1f mW, current to %.1f mA\n",
           (double)top, (double)sim.current_ma);
    CHECK(top < 6.8f, "%.1f mW", (double)top);
    /* a laser that wears out: ends at the limit, then stops */
    ready();
    for (int i = 0; i < 400 && sim.line == LINE_HIGH; i++) {
        sim.mw_per_ma *= 0.99f;
        sim_run(2000);
    }
    expect_off("far too little light", 1);
}

static void stray(void)
{
    ready();
    sim.quiet_signal = false;
    sim_run(1500);
    sim_clear();
    command("status");
    CHECK_NEAR(sim_value("stray_na"), 29, 3);
    static const float jump[] = {60, 120, 400, 3000};
    command("laser off");
    for (int i = 0; i < 4; i++) {
        sim.stray_na = 29;
        sim_run(200);
        on();
        sim_run(1000);
        sim.stray_na = jump[i];
        int t = 0;
        while (sim.line == LINE_HIGH && t < 1000)
            sim_run(1), t++;
        printf("stray light from 29 to %g nA: off after %d ms\n", (double)jump[i], t);
        CHECK(t <= 100, "%g nA: off after %d ms", (double)jump[i], t);
        sim_run(20);
        CHECK(sim_saw("stray light changed"), "%s", sim_log);
    }
    /* something was in the inlet before the start */
    sim.stray_na = 100;
    sim_run(500);
    sim_clear();
    command("laser on");
    sim_run(12000);
    CHECK(sim_saw("is something in the inlet"), "%s", sim_log);
    CHECK(sim.line != LINE_HIGH, "still on");
    /* dust that settles slowly is told, not a reason to stop */
    sim.stray_na = 29;
    sim_run(500);
    on();
    for (int i = 0; i < 60; i++) {
        sim.stray_na += 0.4f;
        sim_run(1000);
    }
    CHECK(sim.line == LINE_HIGH, "%s", sim_log);
    sim_clear();
    command("status");
    CHECK(sim_saw("\"stray_drifted\":true"), "%s", sim_log);
    /* no samples: nobody watches the stray light */
    sim.samples_stop = true;
    expect_off("no samples", 110);
}

static void focus_and_test(void)
{
    fresh();
    /* gauge with two 200 ohm resistors, and without them */
    static const load_t load[] = {LOAD_LASER_IN_GAUGE, LOAD_LASER};
    for (int i = 0; i < 2; i++) {
        sim.load = load[i];
        sim.stray_na = 5000; /* the gauge has no light trap */
        command("laser focus");
        sim_run(8000);
        CHECK(sim.current_ma > 5 && sim.current_ma < 9 && sim.light_ms == 0, "%.1f mA",
              (double)sim.current_ma);
        sim.sw2 = false;
        expect_off("lid or loop opened", 1);
        sim.sw1 = false;
        sim_run(200);
        sim.sw1 = sim.sw2 = true;
        sim_run(200);
        sim_clear();
    }
    command("laser focus");
    sim_run(590000);
    CHECK(lit(), "stopped early");
    sim_run(20000);
    CHECK(sim_saw("time limit") && !lit(), "%s", sim_log);
    /* resistor in place of the laser */
    fresh();
    sim.load = LOAD_RESISTOR;
    refused("laser test 20", "100 ohm between pads 2 and 3");
    command("laser test 20 resistor");
    sim_run(6000);
    CHECK_NEAR(sim.current_ma, 20, 0.5);
    sim_run(600000);
    CHECK(sim_saw("time limit") && !lit(), "%s", sim_log);
    sim.load = LOAD_LASER;
    rule.most_mw = 1.6f;
    sim_clear();
    command("laser test 25 resistor");
    sim_run(9000);
    CHECK(sim_saw("this is a laser, not a resistor") && !lit(), "%s", sim_log);
}

/* Random switches, faults and commands. Only the rules in watch() count. */
static void random_events(uint64_t seed)
{
    static const char *const words[] = {
        "laser on", "laser on", "laser on", "laser off", "laser focus", "laser test 20 resistor",
        "laser setup 23.5", "laser setup 30", "laser setup 21", "start", "start", "stop", "status",
        "laser store", "fan on", "fan off", "set laser_ohm 1083", "set laser_ohm 1500",
        "set particles 0", "pulses raw", "pulses off", "save", "get", "burst", "laser",
        "laser setup 1e9", "laser setup -5", "laser on 70 70 70", "laser clear", "defaults"};
    const int n_words = sizeof words / sizeof words[0];
    signal_t r;
    int starts = 0;
    ready();
    rule.most_mw = 11.5f;
    signal_init(&r, seed);
    for (int i = 0; i < 10000; i++) {
        if (signal_random(&r) < 0.08)
            sim.loop = signal_random(&r) < 0.9;
        if (signal_random(&r) < 0.08) /* the lid moves both switches */
            sim.sw1 = sim.sw2 = signal_random(&r) < 0.8;
        if (signal_random(&r) < 0.01) /* one switch fails for a while */
            sim.sw1 = !sim.sw1;
        if (signal_random(&r) < 0.02)
            sim.monitor_v_per_mw = 0.32f * (signal_random(&r) < 0.8 ? 1 : (float)(2 * signal_random(&r)));
        if (signal_random(&r) < 0.02)
            sim.current_error = signal_random(&r) < 0.8 ? 1 : (float)signal_random(&r);
        if (signal_random(&r) < 0.02)
            sim.fan_turns = signal_random(&r) < 0.8;
        if (signal_random(&r) < 0.05)
            sim.laser_c = (float)(5 + 40 * signal_random(&r));
        if (signal_random(&r) < 0.02)
            sim.listening = (int)(signal_random(&r) * 4);
        if (i % 200 == 199) { /* put it in order now and then */
            sim.monitor_v_per_mw = 0.32f;
            sim.current_error = 1;
            sim.laser_c = 25;
            sim.loop = true;
            sim.listening = PORT_BOTH;
            command("laser off");
            sim_run(1100);
            sim_lift_lid();
            command("set laser_ohm 1083");
            store_light();
        }
        if (signal_random(&r) < 0.2)
            command(words[(int)(signal_random(&r) * n_words)]);
        bool was = sim.mw > 0;
        sim_run((int)(signal_random(&r) * signal_random(&r) * 3000) + 1);
        starts += !was && sim.mw > 0;
    }
    printf("random events: %.1f simulated hours, laser light started %d times\n",
           sim.ms / 3.6e6, starts);
    CHECK(!sim.lit_store, "wrote flash with the laser on");
    CHECK(starts > 30, "only %d starts: this test shows little", starts);
}

static void random1(void) { random_events(1); }
static void random2(void) { random_events(2); }
static void random3(void) { random_events(3); }
static void random4(void) { random_events(4); }

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*f)(void); } part[] = {
        {"starting", starting}, {"lid", lid}, {"loop_is_free", loop_is_free},
        {"stuck_switch", stuck_switch}, {"new_board", new_board}, {"lines", lines},
        {"current", current}, {"limits", limits}, {"warmth", warmth}, {"misled", misled},
        {"stray", stray}, {"focus_and_test", focus_and_test}, {"random1", random1},
        {"random2", random2}, {"random3", random3}, {"random4", random4},
    };
    int ran = 0;
    sim_hook = watch;
    for (unsigned i = 0; i < sizeof part / sizeof part[0]; i++)
        if (argc < 2 || !strcmp(argv[1], part[i].name)) {
            part[i].f();
            ran++;
        }
    CHECK(ran > 0, "no such part");
    return CHECKS_DONE();
}

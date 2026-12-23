/* Micro's laser control on the simulated board: every way to turn it on, and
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
    bool open = !(sim.loop && sim.trap && sim.front && sim.rear);
    rule.open_ms = open && sim.enable ? rule.open_ms + 1 : 0;
    CHECK(rule.open_ms < 60, "enable stayed high for %d ms with a switch open", rule.open_ms);
    CHECK(!(sim.set_connected && !sim.enable), "setting without enable");
    rule.over_ms = sim.current_ma > rule.limit_ma + 2 ? rule.over_ms + 1 : 0;
    CHECK(rule.over_ms < 5, "%.1f mA for %d ms", (double)sim.current_ma, rule.over_ms);
    rule.bright_ms = rule.most_mw > 0 && sim.mw > rule.most_mw ? rule.bright_ms + 1 : 0;
    CHECK(rule.bright_ms < 10, "%.1f mW for %d ms", (double)sim.mw, rule.bright_ms);
    if (sim.enable && !rule.was_on)
        CHECK(rule.may_start, "turned on without a command");
    if (rule.was_on && !sim.enable)
        rule.may_start = false; /* from here on it needs a new command */
    rule.was_on = sim.enable;
}

static void command(const char *t)
{
    if (!strncmp(t, "laser on", 8) || !strncmp(t, "laser focus", 11) || !strncmp(t, "laser setup", 11) ||
        !strncmp(t, "laser test", 10) || !strcmp(t, "start"))
        rule.may_start = true;
    sim_command(t);
}

/* A new instrument, its cover taken off once */
static void fresh(void)
{
    memset(&rule, 0, sizeof rule);
    rule.limit_ma = 34;
    rule.most_mw = 8.2f;
    sim_blank();
    sim_reset(1);
    sim.quiet_signal = true;
    sim_run(200);
    sim_lift_cover();
}

static bool lit(void) { return sim.current_ma > 0.5f; }

static void run_until(const char *text, int ms)
{
    while (!sim_saw(text) && ms-- > 0)
        sim_run(1);
    CHECK(sim_saw(text), "expected \"%s\" in: %.600s", text, sim_log);
}

static void setup(float ma)
{
    char c[40];
    snprintf(c, sizeof c, "laser setup %.2f", (double)ma);
    sim_clear();
    command(c);
    run_until("\"laser on\"", 15000);
}

/* What the builder does: raise the current 1 mA at a time until the threshold
 * shows, then go 10 mA above it. */
static double find_threshold(void)
{
    for (int ma = 8; ma < 34; ma++) {
        setup((float)ma);
        sim_clear();
        command("status");
        if (sim_value("laser_threshold_ma") > 0)
            break;
    }
    return sim_value("laser_threshold_ma");
}

static void store_light(void)
{
    command("laser clear");
    setup((float)find_threshold() + 9);
    sim_clear();
    command("status"); /* it is better known now */
    setup((float)sim_value("laser_threshold_ma") + 10);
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
    run_until("\"laser on\"", 15000);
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
    while (sim.enable && i++ < within_ms)
        sim_run(1);
    CHECK(!sim.enable, "still on after %d ms", within_ms);
    sim_run(20);
    CHECK(sim_saw(why), "expected \"%s\" in: %.600s", why, sim_log);
    sim_run(3000);
    CHECK(!sim.enable && !lit(), "came back on after: %s", why);
}

static void refused(const char *cmd, const char *why)
{
    sim_clear();
    int before = sim.light_ms;
    command(cmd);
    sim_run(11000);
    CHECK(sim_saw(why), "%s: expected \"%s\" in: %.600s", cmd, why, sim_log);
    CHECK(!sim.enable && sim.light_ms == before, "%s: gave light", cmd);
}

static void starting(void)
{
    fresh();
    sim_run(9000);
    CHECK(sim.light_ms == 0, "on at power-up");
    refused("laser on", "no light stored");
    refused("start", "no light stored");
    store_light();
    int before = sim.light_ms;
    CHECK(before > 0, "no light while storing");
    /* the program restarts: settings are kept, and the laser stays off */
    sim_reset(2);
    sim_run(9000);
    CHECK(sim.light_ms == 0, "on after a restart");
    on();
    CHECK_NEAR(sim.mw, 7.6, 0.3);
    command("laser off");
    CHECK(!sim.enable, "off is not immediate");
    sim_run(2);
    CHECK(!lit(), "still lit");
}

static void switches(void)
{
    /* each switch, at each stage of starting */
    static const int when[] = {10, 200, 303, 310, 340, 700, 2000, 4500, 11000};
    for (int s = 0; s < 3; s++)
        for (int k = 0; k < 9; k++) {
            fresh();
            store_light();
            bool *sw = s == 0 ? &sim.trap : s == 1 ? &sim.front : &sim.rear;
            sim_clear();
            command("laser on");
            sim_run(when[k]);
            *sw = false;
            sim_run(1);
            CHECK(!lit(), "lit with switch %d open", s);
            sim_run(400);
            CHECK(!sim.enable, "enable still high, switch %d, %d ms", s, when[k]);
            *sw = true;
            sim_run(5000);
            CHECK(!lit(), "closing it restarted the laser");
            CHECK(sim_saw("laser off"), "no message, switch %d, %d ms", s, when[k]);
        }
    /* A bounce shorter than the tick must stop it too. */
    ready();
    sim.rear = false;
    sim_run(1);
    sim.rear = true;
    expect_off("a switch opened", 1);
    /* the cover is off */
    sim_lift_cover();
    sim.front = sim.rear = false;
    sim_run(100);
    refused("laser on", "cover is open");
    sim.front = sim.rear = true;
    sim_run(100);
    on();
    /* the light trap is out */
    command("laser off");
    sim_run(100);
    sim.trap = false;
    refused("laser on", "a switch opened");
    refused("laser on", "seen open first");
    sim.trap = true;
    sim_lift_cover();
    on();
}

/* One cover switch stays closed when the cover comes off. */
static void stuck_switch(void)
{
    for (int s = 0; s < 2; s++) {
        bool *good = s ? &sim.front : &sim.rear;
        ready();
        *good = false;
        expect_off("a switch opened", 1);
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
        /* repaired: taking the cover off opens both */
        sim_lift_cover();
        on();
        CHECK(sim.mw > 7, "no light after the repair");
    }
}

static void new_board(void)
{
    memset(&rule, 0, sizeof rule);
    rule.limit_ma = 34;
    rule.most_mw = 8.2f;
    sim_blank();
    sim_reset(1);
    sim.quiet_signal = true;
    sim_run(300);
    refused("laser setup 20", "a switch is stuck");
    sim_lift_cover();
    command("laser setup 8");
    sim_run(5000);
    CHECK(lit(), "%s", sim_log);
    command("laser off");
    /* an ordinary power-up needs no opening */
    sim_reset(2);
    sim.quiet_signal = true;
    sim_run(300);
    command("laser setup 8");
    sim_run(5000);
    CHECK(lit(), "%s", sim_log);
    /* flash that can't be written keeps the laser off */
    for (int trouble = 1; trouble <= 2; trouble++) {
        ready();
        sim.flash_trouble = trouble;
        sim_clear();
        sim.rear = false;
        sim_run(300);
        CHECK(sim_saw("memory fault"), "%s", sim_log);
        sim.rear = true;
        sim_run(200);
        refused("laser on", "a switch is stuck");
        sim.flash_trouble = 0;
        sim_run(2000); /* now it is written: a switch may be stuck */
        sim.flash_trouble = trouble;
        sim_lift_cover();
        refused("laser on", "a switch is stuck");
        sim.flash_trouble = 0;
        sim_run(2000);
        on();
        CHECK(!sim.lit_store, "wrote flash with the laser on");
    }
}

/* Wires that are broken before the start */
static void lines(void)
{
    ready();
    command("laser off");
    sim_run(100);
    sim.ok_line = 1;
    refused("laser on", "wiring fault");
    sim.ok_line = 0;
    refused("laser on", "a switch opened");
    sim.ok_line = -1;
    sim_lift_cover();
    sim.mid_line = 0;
    refused("laser on", "a switch opened");
    sim_lift_cover();
    refused("laser on", "seen open first");
    sim.mid_line = 1;
    refused("laser on", "cover is open");
    sim.mid_line = -1;
    sim_lift_cover();
    on();
    CHECK_NEAR(sim.mw, 7.6, 0.3);
}

/* The host's loop cuts the laser like a switch, but it says nothing about the
 * switches, so the cover may stay on. */
static void loop(void)
{
    ready();
    command("laser off");
    sim_run(100);
    int stores = sim.cover_stores;
    sim.loop = false;
    refused("laser on", "loop is open");
    sim.loop = true;
    sim_run(5000);
    CHECK(!sim.enable, "closing the loop started the laser");
    on();
    static const int when[] = {10, 200, 303, 310, 340, 700, 2000, 4500, 11000};
    for (int k = 0; k < 9; k++) {
        command("laser off");
        sim_run(100);
        sim_clear();
        command("laser on");
        sim_run(when[k]);
        sim.loop = false;
        sim_run(1);
        CHECK(!lit(), "lit with the loop open");
        sim_run(400);
        CHECK(!sim.enable && sim_saw("loop is open"), "%d ms: %s", when[k], sim_log);
        sim.loop = true;
        sim_run(5000);
        CHECK(!lit(), "closing it restarted the laser");
        on();
    }
    CHECK(sim.cover_stores == stores, "asked for the cover");
    /* a switch, with the loop closed or opened a little later */
    for (int k = 0; k < 2; k++) {
        sim.rear = false;
        sim_run(1);
        sim.loop = k == 0;
        sim_run(300);
        sim.rear = sim.loop = true;
        sim_run(300);
        refused("laser on", "seen open first");
        sim_lift_cover();
        on();
    }
    /* the cover comes off while the loop is open: both switches are seen */
    sim.loop = false;
    sim_run(300);
    sim_lift_cover();
    sim.loop = true;
    sim_run(100);
    on();
    /* the wire that reads the loop */
    command("laser off");
    sim_run(100);
    sim.loop_line = 1;
    refused("laser on", "wiring fault");
    sim.loop_line = 0;
    refused("laser on", "a line is broken");
    sim.loop_line = -1;
    refused("laser on", "seen open first");
    sim_lift_cover();
    on();
    sim.loop_line = 0;
    expect_off("a line is broken", 5);
    sim.loop_line = -1;
    sim_lift_cover();
    on();
    /* A switch that must be seen open is not forgotten when the loop opens,
     * nor by a power cut. */
    sim.front = false;
    expect_off("a switch opened", 1);
    sim.front = true;
    for (int k = 0; k < 2; k++) {
        sim.loop = false;
        refused("laser on", "seen open first");
        sim.loop = true;
        refused("laser on", "seen open first");
        sim_reset(4);
        sim.quiet_signal = true;
        sim_run(200);
    }
    sim_lift_cover();
    on();
}

static void current(void)
{
    ready();
    sim.imon_error = 1.3f;
    expect_off("current", 60);
    sim.imon_error = 1;
    on();
    sim.load = LOAD_NOTHING; /* the plug comes off, thermistor and all */
    expect_off("laser", 60);
    refused("laser on", "thermistor");
    sim.ntc_ratio = 0.5f; /* only the laser's own wire is broken */
    refused("laser on", "current does not match");
    sim.ntc_ratio = 0;
    sim.load = LOAD_LASER;
    on();
    rule.limit_ma = 60;
    rule.most_mw = 0;
    sim.current_error = 1.8f;
    int t = 0;
    while (sim.enable && t < 200)
        sim_run(1), t++;
    CHECK(t <= 10, "%d ms at too much current", t);
    sim.current_error = 1;
    sim.leak_ma = 3;
    sim_run(100);
    sim_clear();
    command("laser on");
    sim_run(3000);
    CHECK(sim_saw("current flows with the setting at zero") && !sim.enable, "%s", sim_log);
}

static void jumper(void)
{
    ready();
    command("laser off");
    sim_run(100);
    sim.jp1 = false;
    refused("laser on", "jumper JP1 is off");
    sim.jp1 = true;
    refused("laser focus 12", "remove jumper JP1");
    /* the two ways of reading it disagree */
    sim.jp1_error = 0.08f;
    refused("laser on", "can't tell if jumper");
    sim.jp1_error = 0;
    sim.jp1 = false;
    sim.jp1_error = -0.08f;
    refused("laser focus 12", "can't tell if jumper");
    sim.jp1_error = 0;
    /* it falls off while the laser is on: the current halves */
    sim.jp1 = true;
    on();
    sim.jp1 = false;
    expect_off("", 200);
}

static void limits(void)
{
    fresh();
    refused("laser setup 34.5", "above the current limit");
    refused("laser setup 5", "at least 6 mA");
    refused("laser setup nan", "plain numbers");
    refused("laser setup 22mA", "plain numbers");
    refused("laser focus 16.5", "16 mA at most");
    refused("laser store", "needs: laser setup");
    /* setup can't go far above the threshold, even if asked to */
    static const float th[] = {5.5f, 8, 11, 16, 20};
    for (int i = 0; i < 5; i++) {
        fresh();
        sim.threshold_25 = th[i];
        sim_clear();
        command("laser setup 34");
        sim_run(15000);
        CHECK(sim_saw("too bright"), "threshold %g: %s", (double)th[i], sim_log);
        CHECK(!sim.enable, "still on");
    }
    /* storing needs the right light */
    fresh();
    setup(9);
    sim_run(6000);
    sim_clear();
    command("laser store");
    CHECK(sim_saw("no laser light yet"), "%s", sim_log);
    setup(17);
    sim_run(6000);
    sim_clear();
    command("laser store");
    CHECK(sim_saw("choose a current 10 mA above"), "%s", sim_log);
    command("status");
    CHECK_NEAR(sim_value("laser_threshold_ma"), 11, 0.3);
    /* once stored, nothing goes above it */
    store_light();
    sim_clear();
    command("status");
    CHECK_NEAR(sim_value("laser_limit_ma"), 21, 0.4);
    refused("laser setup 21.5", "above the stored current");
    /* a laser that no resistor suits */
    fresh();
    sim.threshold_25 = 25;
    sim.trap_v_per_mw = 0.3f;
    sim_clear();
    command("laser setup 34");
    sim_run(25000);
    command("laser store");
    CHECK(sim_saw("don't use this laser"), "%s", sim_log);
}

/* Diodes as different as the data sheet allows, and lasers turned in their
 * holder, so that the trap reflects up to ten times as much */
static void diodes(void)
{
    static const float th[] = {5.5f, 11, 20}, slope[] = {0.4f, 0.75f, 1.0f}, trap[] = {0.033f, 0.1f, 0.22f};
    for (int a = 0; a < 3; a++)
        for (int b = 0; b < 3; b++)
            for (int c = 0; c < 3; c++) {
                fresh();
                rule.most_mw = 10.6f;
                sim.threshold_25 = th[a];
                sim.mw_per_ma = slope[b];
                sim.trap_v_per_mw = trap[c];
                double found = find_threshold();
                CHECK_NEAR(found, th[a], 0.8);
                store_light();
                on();
                CHECK_NEAR(sim.mw, 10 * slope[b], 0.45 * slope[b] + 0.1);
                CHECK(sim.mw < 10.3f, "%.2f mW", (double)sim.mw);
                if (c == 0)
                    printf("threshold %4.1f mA, %.2f mW/mA: %.1f mA, %.1f mW, signal %.2f V\n", (double)th[a],
                           (double)slope[b], (double)sim.current_ma, (double)sim.mw, (double)(sim.mw * trap[c]));
            }
}

/* Steady light while the air gets warmer or colder */
static void warmth(void)
{
    fresh();
    sim.laser_c = 35;
    store_light(); /* as told in the README: after it has warmed up */
    on();
    float stored = sim.mw, top = sim.current_ma;
    for (int c = 35; c >= 0; c--) {
        sim.laser_c = (float)c;
        sim_run(4000);
        CHECK(fabsf(sim.mw - stored) < 0.3f, "%d C: %.2f mW", c, (double)sim.mw);
    }
    printf("35 C: %.1f mA. 0 C: %.1f mA. Light %.2f and %.2f mW\n", (double)top, (double)sim.current_ma,
           (double)stored, (double)sim.mw);
    /* warmer than when it was stored: the current stays, the light falls */
    for (int c = 1; c <= 54; c++) {
        sim.laser_c = (float)c;
        sim_run(4000);
        CHECK(sim.current_ma <= top + 0.2f, "%d C: %.1f mA", c, (double)sim.current_ma);
    }
    sim_run(20000);
    sim_clear();
    command("status");
    CHECK(sim_saw("at its limit"), "%s", sim_log);
    CHECK_NEAR(sim_value("light"), sim.mw / stored, 0.03);
    printf("54 C: %.1f mA, %.2f mW\n", (double)sim.current_ma, (double)sim.mw);
    /* starting at any warmth */
    command("laser off");
    static const int start[] = {-4, 10, 25, 40, 50};
    for (int i = 0; i < 5; i++) {
        sim.laser_c = (float)start[i];
        sim_run(100);
        on();
        sim_run(10000);
        printf("start at %d C: %.1f mA, %.2f mW\n", start[i], (double)sim.current_ma, (double)sim.mw);
        CHECK(sim.mw < stored + 0.3f && sim.mw > (start[i] < 40 ? stored - 0.3f : 0.7f * stored), "%.2f mW",
              (double)sim.mw);
        command("laser off");
        sim_run(20);
    }
}

/* The trap's photodiode, its wiring, or the beam's way to it */
static void misled(void)
{
    static const float factor[] = {0, 0.1f, 0.45f, 2};
    for (int i = 0; i < 4; i++) {
        ready();
        command("laser off");
        sim_run(100);
        sim.trap_v_per_mw = 0.033f * factor[i];
        float top = 0;
        sim_clear();
        command("laser on");
        for (int t = 0; t < 15000; t++) {
            sim_run(1);
            top = fmaxf(top, sim.mw);
        }
        printf("signal times %g at the start: off, reached %.1f mW\n", (double)factor[i], (double)top);
        CHECK(sim_saw("far too little light") || sim_saw("in a new way"), "%s", sim_log);
        CHECK(!sim.enable, "%g: still on", (double)factor[i]);
    }
    /* the same while it runs: off at once, and before the current was raised */
    for (int i = 0; i < 4; i++) {
        ready();
        float ma = sim.current_ma, top = ma;
        sim.trap_v_per_mw = 0.033f * factor[i];
        sim_clear();
        int t = 0;
        for (; t < 100 && sim.enable; t++) {
            sim_run(1);
            top = fmaxf(top, sim.current_ma);
        }
        printf("signal times %g while on: off after %d ms\n", (double)factor[i], t);
        CHECK(!sim.enable, "%g: still on", (double)factor[i]);
        sim_run(20);
        CHECK(sim_saw("changed suddenly") || sim_saw("too bright") || sim_saw("far too little light"), "%s", sim_log);
        CHECK(top < ma + 0.1f, "went from %.1f to %.1f mA", (double)ma, (double)top);
    }
    /* setup with a dead photodiode: it can't find the threshold, and stops
     * before the hardware's limit */
    fresh();
    sim.trap_v_per_mw = 0;
    rule.most_mw = 12;
    sim_clear();
    command("laser setup 34");
    sim_run(15000);
    CHECK(sim_saw("far too little light") && !sim.enable, "%s", sim_log);
    /* and with the strongest diode and a photodiode that is nearly dead:
     * enough signal to be seen, too little to show the threshold well */
    for (int part = 10; part <= 60; part += 5) {
        fresh();
        sim.threshold_25 = 5;
        sim.mw_per_ma = 1;
        sim.trap_v_per_mw = 0.033f / (float)part;
        rule.most_mw = 24;
        sim_clear();
        command("laser setup 34");
        float top = 0;
        for (int t = 0; t < 15000; t++) {
            sim_run(1);
            top = fmaxf(top, sim.mw);
        }
        const char *why = strstr(sim_log, "laser off");
        printf("setup with 1/%d of the signal: reached %.1f mW, %.40s\n", part, (double)top, why ? why + 12 : "still on");
        CHECK(!sim.enable && top < 23.5f, "%.1f mW, %s", (double)top, sim_log);
    }
    /* A reading that fades slowly must not raise the light. */
    ready();
    float top = 0, was = sim.mw;
    for (int i = 0; i < 400 && sim.enable; i++) {
        sim.trap_v_per_mw *= 0.9966f;
        sim_run(1000);
        top = fmaxf(top, sim.mw);
    }
    printf("signal fades slowly: light from %.2f to %.2f mW at most\n", (double)was, (double)top);
    CHECK(top < was + 0.3f, "%.2f mW", (double)top);
    expect_off("far too little light", 1);
    /* "monitor 2", running without the photodiode, must not exist */
    sim_clear();
    command("set monitor 2");
    CHECK(sim_saw("error"), "%s", sim_log);
}

static void stray(void)
{
    ready();
    sim.quiet_signal = false;
    sim_run(1500);
    sim_clear();
    command("status");
    CHECK_NEAR(sim_value("stray_na"), 20, 3);
    static const float jump[] = {50, 120, 280, 900};
    command("laser off");
    for (int i = 0; i < 4; i++) {
        sim.stray_na = 20;
        sim_run(200);
        on();
        sim_run(1000);
        sim.stray_na = jump[i];
        int t = 0;
        while (sim.enable && t < 1000)
            sim_run(1), t++;
        printf("stray light from 20 to %g nA: off after %d ms\n", (double)jump[i], t);
        CHECK(t <= 100, "%g nA: off after %d ms", (double)jump[i], t);
        sim_run(20);
        CHECK(sim_saw("stray light changed"), "%s", sim_log);
    }
    /* something was in the inlet before the start */
    sim.stray_na = 100;
    sim_run(500);
    sim_clear();
    command("laser on");
    sim_run(15000);
    CHECK(sim_saw("is something in the inlet"), "%s", sim_log);
    CHECK(!sim.enable, "still on");
    /* dust that settles slowly is told, not a reason to stop */
    sim.stray_na = 20;
    sim_run(500);
    on();
    for (int i = 0; i < 60; i++) {
        sim.stray_na += 0.4f;
        sim_run(1000);
    }
    CHECK(sim.enable, "%s", sim_log);
    sim_clear();
    command("status");
    CHECK(sim_saw("\"stray_drifted\":true"), "%s", sim_log);
    /* thick smoke must not look like stray light */
    sim.per_cm3 = 5000;
    command("fan on");
    sim_run(5000);
    CHECK(sim.enable, "smoke stopped the laser: %.600s", sim_log);
    /* no samples: nobody watches the stray light */
    sim.samples_stop = true;
    expect_off("no samples", 110);
}

static void temperature(void)
{
    static const struct { float ratio, c; const char *why; } t[] = {
        {0.999f, 25, "thermistor"}, {0.001f, 25, "thermistor"}, {0, 57, "warmer than 55"}, {0, -8, "colder than -5"}};
    for (int i = 0; i < 4; i++) {
        ready();
        sim.ntc_ratio = t[i].ratio;
        sim.laser_c = t[i].c;
        expect_off(t[i].why, 3);
        refused("laser on", t[i].why);
    }
}

static void focus_and_test(void)
{
    fresh();
    sim.jp1 = false;
    sim.stray_na = 700; /* the focus tool reflects a lot */
    command("laser focus 16");
    sim_run(10000);
    CHECK_NEAR(sim.current_ma, 16, 0.6);
    sim_run(17000);
    CHECK(lit(), "stopped early");
    sim_run(4000);
    CHECK(sim_saw("time limit") && !lit(), "%s", sim_log);
    command("laser focus 14");
    sim_run(6000);
    sim.front = false;
    expect_off("a switch opened", 1);
    /* resistor in place of the laser */
    fresh();
    sim.load = LOAD_RESISTOR;
    refused("laser test 20", "47 ohm in its place");
    command("laser test 30 resistor");
    sim_run(8000);
    CHECK_NEAR(sim.current_ma, 30, 0.6);
    sim_run(600000);
    CHECK(sim_saw("time limit") && !lit(), "%s", sim_log);
    sim.load = LOAD_LASER;
    refused("laser test 30 resistor", "this is a laser, not a resistor");
    sim.ntc_ratio = 0.999f; /* only its thermistor is off */
    rule.most_mw = 1.6f;
    sim_clear();
    command("laser test 30 resistor");
    sim_run(9000);
    CHECK(sim_saw("this is a laser, not a resistor") && !lit(), "%s", sim_log);
}

/* Random switches, faults and commands. Only the rules in watch() count. */
static void random_events(uint64_t seed)
{
    static const char *const words[] = {
        "laser on", "laser on", "laser on", "laser off", "laser focus 12", "laser test 20 resistor",
        "laser setup 21", "laser setup 34", "laser setup 12", "start", "start", "stop", "status",
        "laser store", "fan on", "fan off", "set autostart 1", "set autostart 0",
        "set particles 0", "pulses raw", "pulses off", "save", "get", "burst", "laser", "flow 2.5",
        "time 1800000000", "laser setup 1e9", "laser setup -5", "laser on 70 70 70", "laser clear", "defaults"};
    const int n_words = sizeof words / sizeof words[0];
    int starts = 0;
    ready();
    rule.most_mw = 12;
    sim_card.there = true;
    sim_card.busy_ms = 5;
    sim_card_format(true, 0);
    sim_reset(seed); /* restarts with the laser on */
    rule.was_on = false;
    sim.quiet_signal = true;
    for (int i = 0; i < 10000; i++) {
        if (sim_random() < 0.05)
            sim.trap = sim_random() < 0.9;
        if (sim_random() < 0.05)
            sim.loop = sim_random() < 0.9;
        if (sim_random() < 0.08) /* the cover moves both switches */
            sim.front = sim.rear = sim_random() < 0.8;
        if (sim_random() < 0.01) /* one switch fails for a while */
            sim.front = !sim.front;
        if (sim_random() < 0.02)
            sim.trap_v_per_mw = 0.033f * (sim_random() < 0.8 ? 1 : (float)(2 * sim_random()));
        if (sim_random() < 0.02)
            sim.current_error = sim_random() < 0.8 ? 1 : (float)sim_random();
        if (sim_random() < 0.02)
            sim.jp1 = sim_random() < 0.8;
        if (sim_random() < 0.05)
            sim.laser_c = (float)(5 + 40 * sim_random());
        if (sim_random() < 0.02)
            sim.listening = (int)(sim_random() * 4);
        if (sim_random() < 0.02)
            sim_card.there = !sim_card.there;
        if (i % 200 == 199) { /* put it in order now and then */
            sim.trap_v_per_mw = 0.033f;
            sim.current_error = 1;
            sim.laser_c = 25;
            sim.loop = sim.trap = sim.jp1 = true;
            sim.listening = PORT_SERIAL | PORT_USB;
            command("stop");
            sim_run(100);
            sim_lift_cover();
            store_light();
        }
        if (sim_random() < 0.2)
            command(words[(int)(sim_random() * n_words)]);
        bool was = sim.mw > 0.5f;
        sim_run((int)(sim_random() * sim_random() * 4000) + 1);
        starts += !was && sim.mw > 0.5f;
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
        {"starting", starting}, {"switches", switches}, {"stuck_switch", stuck_switch},
        {"new_board", new_board}, {"lines", lines}, {"loop", loop}, {"current", current}, {"jumper", jumper},
        {"limits", limits}, {"diodes", diodes}, {"warmth", warmth}, {"misled", misled},
        {"stray", stray}, {"temperature", temperature}, {"focus_and_test", focus_and_test},
        {"random1", random1}, {"random2", random2}, {"random3", random3}, {"random4", random4},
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

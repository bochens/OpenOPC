/* The whole instrument, from the start command to concentrations. */
#include "card.h"
#include "check.h"
#include "instrument.h"
#include "sim_board.h"
#include "sim_wire.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int checks_failed;

static void fresh(uint64_t seed, double per_cm3)
{
    memset(sim.flash, 0xFF, sizeof sim.flash);
    memset(sim.cover_log, 0xFF, sizeof sim.cover_log);
    sim_reset(seed);
    sim.signal.per_cm3 = per_cm3;
    sim_run(200);
    sim_lift_cover();
    sim_command("set monitor 2");
    sim_command("set interval 5");
}

static void measuring(void)
{
    static const double conc[] = {20, 600};
    static const char *const table[] = {"\"size_table\":\"outdoor air, index 1.50\"",
                                        "\"size_table\":\"polystyrene spheres, index 1.59\""};
    for (int i = 0; i < 2; i++) {
        fresh((uint64_t)i, conc[i]);
        if (i == 1) {
            sim_command("set particles 0"); /* the first round uses the default */
            sim.signal.kind = PARTICLES_SPHERES;
        }
        sim_command("start");
        sim_run(22000);
        CHECK(sim_saw("counting"), "%s", sim_log);
        sim_clear();
        sim_run(5200);
        /* every simulated particle is larger than 0.2 um */
        double found = sim_value("per_cm3") + sim_value("below") /
                       sim_value("volume_cm3") / sim_value("live");
        double n = conc[i] * 5;
        printf("%3.0f per cm3 made, %.1f found, live %.3f, flow %.3f\n", conc[i], found,
               sim_value("live"), sim_value("flow_cm3_s"));
        CHECK_NEAR(found / conc[i], 1, 3.5 / sqrt(n) + 0.01);
        CHECK_NEAR(sim_value("flow_cm3_s"), sim.flow, 0.02);
        CHECK_NEAR(sim_value("volume_cm3"), 5, 0.3);
        CHECK_NEAR(sim_value("pressure_hpa"), 1006.5, 0.1);
        CHECK_NEAR(sim_value("laser_ma"), 130, 2);
        CHECK_NEAR(sim_value("stray_na"), 200, 10);
        CHECK(sim_value("smallest_um") > 0.15 && sim_value("smallest_um") < 0.22 &&
              !sim_saw("too noisy") && !sim_saw("rejected as"), "smallest %g um", sim_value("smallest_um"));
        CHECK(sim_saw("size not calibrated") && !sim_saw("supply voltage low") &&
              !sim_saw("flow off target"), "%s", sim_log);
        CHECK(sim_saw(table[i]) && !sim_saw(table[1 - i]), "%s", sim_log);
        CHECK(!sim_saw("too long\"}"), "report did not fit");
        sim_clear();
        sim_command("set particles 1");
        CHECK(sim_saw("stop first"), "table changed while counting");
        sim_command("status");
        CHECK(sim_saw(table[i]), "%s", sim_log);
        sim_command("stop");
        sim_run(200);
        CHECK(!sim.enable && !sim.pump_on, "still running after stop");
    }
}

/* With a filter on the inlet: clean air passes. A leak, a blocked filter and a
 * counter that can't see its smallest particles don't. */
static void zero_test(void)
{
    static const struct { double per_cm3, noise; float weaker; bool pass; const char *text; } t[] = {
        {0, 0, 1, true, "\"false_counts\":0"},
        {0, 0, 0.6f, true, "\"false_counts\":0"}, /* the filter takes 40% of the pump's strength */
        {0.05, 0, 1, false, "\"allowed_counts\":1"},
        {0, 0.4, 1, false, "too noisy"},
    };
    for (int i = 0; i < 4; i++) {
        fresh((uint64_t)(20 + i), 300); /* room air first */
        if (t[i].noise > 0)
            sim.signal.white_na = t[i].noise;
        sim_command("zero 0");
        CHECK(sim_saw("1 to 1440 minutes"), "%s", sim_log);
        sim_command("zero ten");
        CHECK(sim_saw("give the minutes"), "%s", sim_log);
        sim_clear();
        sim_command("zero 5");
        sim_run(20000);
        CHECK(sim_saw("flushing") && !sim_saw("counting"), "%s", sim_log);
        sim_command("status");
        CHECK(sim_saw("\"zero_test\":true"), "%s", sim_log);
        sim.signal.per_cm3 = t[i].per_cm3; /* the filter's air arrives */
        sim.pump_gain *= t[i].weaker;
        sim_run(65000);
        CHECK(sim_saw("\"counting\""), "%s", sim_log);
        sim_clear();
        sim_run(290000);
        CHECK(!sim_saw("\"type\":\"result\"") && !sim_saw("\"type\":\"zero\""), "%s", sim_log);
        sim_run(15000);
        CHECK(sim_saw("\"type\":\"zero\""), "%s", sim_log);
        CHECK(sim_saw(t[i].pass ? "\"pass\":true" : "\"pass\":false") && sim_saw(t[i].text), "%s", sim_log);
        CHECK_NEAR(sim_value("seconds"), 300, 0.1);
        if (t[i].weaker > 0.5f)
            CHECK_NEAR(sim_value("flow_cm3_s"), 1, 0.02);
        printf("%.2f per cm3, noise %.2f nA, pump at %.0f%%: %.0f false counts in %.0f s, flow %.2f cm3/s, pump %.1f V\n",
               t[i].per_cm3, t[i].noise, (double)t[i].weaker * 100, sim_value("false_counts"), sim_value("seconds"),
               sim_value("flow_cm3_s"), sim_value("pump_v"));
        CHECK(!sim.enable && !sim.pump_on, "still running after the test");
        sim_clear();
        sim.pump_gain /= t[i].weaker;
        sim_command("start"); /* an ordinary measurement afterwards */
        sim_run(35000);
        CHECK(sim_saw("\"type\":\"result\"") && !sim_saw("flushing"), "%s", sim_log);
    }
}

/* Noise raises the threshold by itself. The result must then say that small
 * particles are missed, and not just show a lower count. */
static void noisy(void)
{
    static const struct { double flicker, noise; const char *warning; } t[] = {
        {0, 0.4, "too noisy"}, {0.03, 0, "rejected as too short"},
    };
    for (int i = 0; i < 2; i++) {
        fresh(10, 100);
        sim.signal.flicker = t[i].flicker;
        if (t[i].noise > 0)
            sim.signal.white_na = t[i].noise;
        sim_command("start");
        sim_run(22000);
        sim_clear();
        sim_run(5200);
        printf("flicker %g, noise %g nA: smallest %.2f um, %.1f of 100 per cm3 counted\n",
               t[i].flicker, t[i].noise, sim_value("smallest_um"), sim_value("per_cm3"));
        CHECK(sim_saw(t[i].warning), "%s", sim_log);
    }
}

static void blinks(const char *when, int ms, int blue, int yellow)
{
    int b = sim.blinks[0], y = sim.blinks[1];
    sim_run(ms);
    b = sim.blinks[0] - b, y = sim.blinks[1] - y;
    CHECK(b == blue && y == yellow, "%s: blue came on %d times, yellow %d times in %d ms", when, b, y, ms);
}

static void lights(void)
{
    sim_card = (sim_card_t){.there = true, .busy_ms = 2};
    sim_card_format(true, 0);
    fresh(21, 50);
    sim_run(20000);
    blinks("ready", 12000, 4, 0);
    sim_command("set interval 3");
    sim_command("start");
    sim_run(24000);
    blinks("measuring, saving", 12000, 8, 0);
    CHECK(sim.leds == 1, "lights %d", sim.leds);
    sim_wire.fitted = false;
    sim_run(3000);
    blinks("no outside sensor", 12000, 8, 12);
    sim_wire.fitted = true;
    sim_run(3000);
    sim.sw1 = false;
    sim_run(1000);
    blinks("stopped by the cover", 12000, 0, 48);
}

/* The sensor outside the box may be plugged in and pulled out at any time */
static void outside(void)
{
    static const char ask[] = "is the outside sensor plugged in?";
    fresh(20, 50);
    sim_wire.temp_c = 12;
    sim_wire.humidity = 60;
    sim_command("set interval 1");
    sim_command("start");
    sim_run(24000);
    sim_clear();
    sim_run(2000);
    CHECK(sim_saw("\"type\":\"result\"") && sim_saw("\"air_c\":12.0") && sim_saw("\"humidity\":60") && !sim_saw(ask), "%s", sim_log);
    double flow = sim_value("flow_cm3_s");

    sim_wire.fitted = false;
    sim_run(2000);
    sim_clear();
    sim_run(2000);
    CHECK(sim_saw("\"type\":\"result\"") && sim_saw("\"air_c\":null") && sim_saw("\"humidity\":null") && sim_saw(ask), "%s", sim_log);
    CHECK(!sim_saw("\"pressure_hpa\":null") && sim.enable, "%s", sim_log);
    CHECK_NEAR(sim_value("flow_cm3_s"), flow, 0.02 * flow);

    sim_wire.humidity = 95;
    sim_wire.fitted = true;
    sim_run(3000);
    sim_clear();
    sim_run(2000);
    CHECK(sim_saw("\"humidity\":95") && !sim_saw(ask) && sim_saw("humid"), "%s", sim_log);
}

static void faults(void)
{
    fresh(3, 50);
    sim_command("start");
    sim_run(22000);
    sim_clear();
    sim.pump_gain = 0;
    sim_run(5000);
    CHECK(sim_saw("no flow"), "%s", sim_log);
    CHECK(!sim.enable && !sim.pump_on, "laser or pump still on without flow");
    CHECK(sim.leds & 2, "fault light went off by itself");
    sim_command("stop");
    sim_run(1200);
    CHECK(!(sim.leds & 2), "fault light still on after stop");

    fresh(4, 50);
    sim_command("start");
    sim_run(22000);
    sim_clear();
    sim.sw1 = false;
    sim_run(200);
    CHECK(sim_saw("measurement stopped") && !sim.pump_on, "%s", sim_log);
    sim.sw1 = true;
    sim_run(5000);
    CHECK(!sim.enable, "restarted");

    fresh(5, 50);
    sim.flow_sensor = false;
    sim_command("start");
    sim_run(6000);
    CHECK(sim_saw("flow sensor not answering") && !sim.enable, "%s", sim_log);

    fresh(5, 50); /* a stuck pump pulls down a weak supply */
    sim.pump_gain = 0;
    sim.pump_ma = 1000;
    sim_command("start");
    sim_run(700);
    CHECK(sim_saw("supply too weak") && sim_saw("measurement stopped") && !sim.pump_on,
          "%s", sim_log);
    fresh(5, 50); /* stuck, but the supply holds */
    sim.pump_gain = 0;
    sim_command("start");
    sim_run(3500);
    CHECK(sim_saw("no flow") && !sim.pump_on, "%s", sim_log);

    fresh(5, 50); /* one of the two pumps fails: too little for the other */
    sim_command("zero 5");
    sim_run(30000);
    sim_clear();
    sim.pump_gain /= 2.5f;
    sim_run(15000);
    CHECK(sim_saw("full speed is not enough") && !sim.enable && !sim.pump_on, "%s", sim_log);

    fresh(5, 50); /* the same, but the other could do it at a higher voltage */
    sim_command("pump store");
    CHECK(sim_saw("not steady"), "%s", sim_log);
    sim_command("pump on");
    sim_run(20000);
    sim_command("pump store");
    sim_command("pump off");
    sim_command("status");
    CHECK(sim_value("pump_normal_v") > 2.3 && sim_value("pump_normal_v") < 2.9, "%s", sim_log);
    sim_command("start");
    sim_run(30000);
    CHECK(sim.pump_on && sim.enable, "%s", sim_log);
    sim_clear();
    sim.pump_gain /= 1.8f;
    sim_run(15000);
    CHECK(sim_saw("far more voltage than stored") && !sim.enable && !sim.pump_on, "%s", sim_log);

    fresh(6, 50);
    sim_command("set monitor 0"); /* as delivered: the choice is not made yet */
    sim_command("start");
    sim_run(20000);
    CHECK(sim_saw("trap photodiode") && !sim.enable && !sim.pump_on, "%s", sim_log);
}

static void lines(void)
{
    fresh(7, 300);
    sim_command("pulses raw");
    sim_command("start");
    sim_run(22000);
    sim_clear();
    sim_run(1000);
    int n = 0, whole = 0;
    for (char *p = sim_log; (p = strstr(p, "P,")); p += 2) {
        size_t len = strcspn(p, "\n");
        n++;
        whole += len > 344 && len < 420;
    }
    printf("raw pulse lines in 1 s: %d\n", n);
    CHECK(n > 220 && n < 380 && whole >= n - 1, "%d lines, %d whole", n, whole);
    sim_command("pulses off");
    sim_clear();
    sim_command("burst");
    sim_run(100);
    CHECK(sim_saw("B,0,") && sim_saw("B,8128,") && sim_saw("burst done"), "burst incomplete");
    sim_clear();
    sim_command("status");
    sim_command("get");
    sim_command("help");
    sim_command("nonsense");
    sim_command("");
    sim_command("set flow 9");
    CHECK(sim_saw("\"state\":\"counting\"") && sim_saw("\"flow_r1\":37.98") &&
          sim_saw("try: help") && !sim_saw("report too long"), "%s", sim_log);
}

/* 8 KB queue and a USB line that is too slow for all raw pulses */
static void slow_usb(void)
{
    static const int rate[] = {800, 300}; /* bytes per ms */
    for (int i = 0; i < 2; i++) {
        fresh(8, 3000);
        sim_command("set interval 1");
        sim_command("pulses raw");
        sim_command("start");
        sim_run(22000);
        sim.usb_rate = rate[i];
        sim_run(1000);
        int results = 0;
        for (int k = 0; k < 80; k++) { /* sim_log holds about 1 s of this */
            sim_clear();
            sim_run(100);
            for (char *p = sim_log; (p = strstr(p, "\"type\":\"result\"")); p++)
                results++;
        }
        sim_run(1000);
        printf("%d kB/s: %d results in 8 s, lost %.0f\n", rate[i], results,
               sim_value("results_lost"));
        CHECK(results >= 7 && sim_value("results_lost") == 0, "%d results", results);
        CHECK(sim_saw("not every pulse was sent"), "missing pulse lines not mentioned");
        sim_clear();
        sim_command("burst");
        for (int k = 0; k < 40 && !sim_saw("burst done"); k++) {
            sim_run(100);
        }
        CHECK(sim_saw("B,8128,") && sim_saw("burst done"), "burst incomplete");
        sim.sw1 = false;
        sim_run(100);
        CHECK(sim_saw("laser off") && sim_saw("measurement stopped"), "fault not told");
    }

    /* a computer that stops reading: the count of lost results is told later */
    fresh(9, 50);
    sim_command("set interval 1");
    sim_command("start");
    sim_run(22000);
    sim.usb_rate = 1;
    sim.usb_queue = 100000; /* full for longer than the 5 s */
    sim_run(5000);
    sim.usb_queue = 0;
    sim.usb_rate = 1000;
    sim_run(2000);
    CHECK(sim_value("results_lost") >= 3, "lost %.0f", sim_value("results_lost"));
}

static char file[1 << 21];
static int lines_in(const char *text, const char *with)
{
    int n = 0;
    for (const char *p = text; (p = strstr(p, with)); p++)
        n++;
    return n;
}

/* Results on the card, with a fast card, a slow one and an old one */
static void card(void)
{
    for (int kind = 0; kind < 3; kind++) {
        sim_card = (sim_card_t){.there = true, .old = kind == 2, .busy_ms = kind == 1 ? 180 : 2};
        sim_card_format(kind != 1, 0);
        sim_clock = 0;
        fresh((uint64_t)kind, 300);
        sim_command("set interval 1");
        sim_command("time 1800000000");
        CHECK(sim_saw("time set") && sim_saw("2027-01-15T08:00:00Z"), "%s", sim_log);
        uint32_t set_at = sim.ms;
        sim_command("start");
        sim_run(22000);
        CHECK(sim_saw("\"counting\""), "%s", sim_log);
        int results = lines_in(sim_log, "\"type\":\"result\"");
        double sum = 0;
        for (int i = 0; i < 40; i++) {
            sim_clear();
            sim_run(1000);
            int n = lines_in(sim_log, "\"type\":\"result\"");
            if (!n)
                continue;
            results += n;
            sum += sim_value("per_cm3");
            CHECK(!sim_saw("pulses lost") && !sim_saw("memory card") && !sim_saw("clock not set"), "%s", sim_log);
            CHECK_NEAR(sim_value("unix_s"), 1.8e9 + (sim.ms - set_at) / 1000.0, 2.1);
        }
        CHECK_NEAR(sim_value("flow_cm3_s"), 1, 0.05);
        sim_command("stop");
        sim_run(12000);
        int size = sim_card_file(1, file, sizeof file);
        printf("%s card, %3d ms per write: %d bytes, %d results, %d writes, %d reads\n",
               kind == 2 ? "old" : "new", sim_card.busy_ms, size, results, sim_card.writes, sim_card.reads);
        CHECK(lines_in(file, "\"type\":\"result\"") == results && results >= 38, "%d in the file, %d sent",
              lines_in(file, "\"type\":\"result\""), results);
        CHECK(strstr(file, "stopped by command") && strstr(file, "\"utc\":\"2027-01-15T08:00:") &&
              lines_in(file, "\"type\":\"settings\"") == 1, "%.300s", file);
        CHECK(size > 0 && file[size - 1] == '\n', "the last line is cut");
        CHECK(!strstr(file, "\nP,"), "pulses went to the card");
        CHECK(sim_card.wrong_crc == 0 && sim_card.too_fast == 0, "%d wrong checks, %d bytes too fast",
              sim_card.wrong_crc, sim_card.too_fast);
        /* the next power-up starts the next file */
        sim_reset(3);
        sim_run(15000);
        CHECK(card_file_number() == 2, "file %d", card_file_number());
        CHECK(sim_card_file(2, file, sizeof file) > 0 && sim_card_file(1, file, sizeof file) == size, "files changed");
        if (kind == 0 && getenv("CARD_IMAGE")) /* to look at with other programs */
            sim_card_save(getenv("CARD_IMAGE"));
    }
}

static void counting(uint64_t seed)
{
    fresh(seed, 300);
    sim_command("start");
    sim_run(22000);
    CHECK(sim_saw("\"counting\""), "%s", sim_log);
    sim_clear();
}

/* Trouble with the card is told, and never stops the measurement. */
static void card_trouble(void)
{
    sim_clock = 1800000000;
    sim_card = (sim_card_t){0};
    sim_card_format(true, 0);
    counting(1);
    sim_run(5200);
    CHECK(sim_saw("\"result\"") && !sim_saw("memory card") && !(sim.leds & 2), "%s", sim_log);
    sim_command("status");
    CHECK(sim_saw("\"card\":\"none\""), "%s", sim_log);
    /* put in while it runs: the file starts with the settings */
    sim_card.there = true;
    sim_card.busy_ms = 2;
    sim_card_plug();
    sim_clear();
    sim_run(12000);
    CHECK(sim_saw("\"memory card\",\"message\":\"ready\"") && sim_saw("\"type\":\"settings\""), "%s", sim_log);
    /* single wrong bits and refused writes are tried again */
    sim_card.bad_reads = 1;
    sim_run(5000);
    sim_card.bad_writes = 1;
    sim_run(20000);
    CHECK(card_state() == CARD_READY, "%s", card_state_text(card_state()));
    /* pulled out while it runs */
    sim_clear();
    sim_card.there = false;
    sim_run(15000);
    CHECK(sim_saw("memory card stopped working") && !sim_saw("pulses lost") && !sim_saw("laser off"), "%s", sim_log);
    CHECK(sim.enable && sim.leds & 2, "the laser went off, or no fault light");
    /* and in again: a new file, and the old one still has its results */
    sim_card.there = true;
    sim_card_plug();
    sim_clear();
    sim_run(25000);
    CHECK(sim_saw("\"ready\"") && card_file_number() == 2 && !(sim.leds & 2), "%s", sim_log);
    CHECK(sim_card_file(1, file, sizeof file) > 3000 && strstr(file, "\"result\""), "first file lost");
    /* a card that hangs */
    sim_card.dead = true;
    sim_clear();
    sim_run(30000);
    CHECK(sim_saw("stopped working") && !sim_saw("pulses lost") && sim.enable, "%s", sim_log);
    sim_card.dead = false;
    sim_command("stop");
    /* a full card */
    sim_card_format(true, 20);
    counting(2);
    sim_run(90000);
    CHECK(sim_saw("memory card full"), "%.600s", sim_log);
    /* one that is not formatted */
    sim_card_format(true, -1);
    counting(3);
    sim_run(6000);
    CHECK(sim_saw("\"result\"") && card_state() == CARD_NONE, "%s", sim_log);
    /* a slow card that stores something just when the laser starts */
    sim_card = (sim_card_t){.there = true, .busy_ms = 450};
    sim_card_format(true, 0);
    for (int i = 0; i < 30; i++) {
        fresh((uint64_t)i, 100);
        sim_run(12000);
        sim_command("start");
        sim_run(8500 + 60 * i);
        sim_command("time 1800000000");
        sim_run(13500 - 60 * i);
        CHECK(sim.enable && sim_saw("\"counting\""), "start %d: %s", i, sim_log);
    }
}

static int busy_line, busy_ms;

static void type_while_busy(void)
{
    static const char *const lines[] = {"start", "stop", "status"};
    if (busy_line == 1)
        busy_ms++;
    if (!sim_in_card_wait || busy_line > 2)
        return;
    instrument_busy_command(lines[busy_line]);
    if (busy_line == 1)
        CHECK(!sim.enable, "laser still on after a stop");
    busy_line++;
}

/* A stop works at once also while a slow card is being written to. */
static void busy_stop(void)
{
    for (int i = 0; i < 2; i++) {
        sim_card = (sim_card_t){.there = true, .busy_ms = 450};
        sim_card_format(true, 0);
        counting(5);
        busy_line = busy_ms = 0;
        sim_clear();
        sim_hook = type_while_busy;
        sim_run(12000);
        sim_hook = NULL;
        printf("stop typed while the card was busy: laser off after %d ms\n", busy_ms);
        CHECK(busy_line == 3, "the card was never busy: %d", busy_line);
        CHECK(!sim.enable && sim_saw("\"type\":\"status\"") && sim_saw("\"state\":\"idle\""), "%s", sim_log);
        sim_run(20000);
        CHECK(!sim.enable && !sim_saw("measurement stopped"), "%s", sim_log);
    }
}

/* The clock keeps the time while the power is off. */
static void clock_time(void)
{
    sim_clock = 0;
    sim_card = (sim_card_t){.there = true, .busy_ms = 2};
    sim_card_format(true, 0);
    counting(1);
    sim_run(5200);
    CHECK(sim_saw("clock not set") && sim_saw("\"unix_s\":null") && sim_saw("\"utc\":\"\""), "%s", sim_log);
    static const char *const wrong[] = {"time", "time 12", "time -1", "time 1800000000x", "time 5000000000", "time now"};
    for (int i = 0; i < 6; i++) {
        sim_command(wrong[i]);
        CHECK(sim_clock == 0, "%s was taken", wrong[i]);
    }
    sim_command("time 1800000000");
    sim_clear();
    sim_run(5200);
    CHECK(!sim_saw("clock not set") && sim_saw("\"utc\":\"2027-01-15T08:00:0"), "%s", sim_log);
    sim_command("stop");
    sim_run(1000);
    /* two days without power */
    sim_clock += 2 * 86400;
    sim_reset(1);
    sim_command("status");
    CHECK(sim_saw("\"utc\":\"2027-01-17T08:00:"), "%s", sim_log);
    /* the battery was empty */
    sim_clock = 0;
    sim_reset(1);
    sim_command("status");
    CHECK(sim_saw("\"utc\":\"\""), "%s", sim_log);
    /* a board without a crystal */
    sim.crystal = false;
    sim_command("time 1800000000");
    CHECK(sim_saw("the clock does not run"), "%s", sim_log);
}

/* Measuring without a computer */
static void autostart(void)
{
    sim_clock = 1800000000;
    sim_card = (sim_card_t){.there = true, .busy_ms = 2};
    sim_card_format(true, 0);
    fresh(4, 300);
    sim_command("set autostart 1");
    CHECK(sim_saw("needs the trap photodiode"), "%s", sim_log);
    sim_command("set monitor 1");
    sim_clear();
    sim_command("set autostart 1");
    CHECK(sim_saw("needs the trap photodiode"), "%s", sim_log);
    /* the setup of the README, shortened */
    for (int ma = 71; ma <= 131; ma += 10) {
        char line[40];
        snprintf(line, sizeof line, "laser on %d", ma > 130 ? 130 : ma);
        sim_command(line);
        sim_run(8000);
        sim_command("laser monitor store");
        sim_command("laser off");
        sim_run(100);
    }
    sim_command("set laser_ma 120");
    sim_clear();
    sim_command("set autostart 1");
    sim_command("save");
    CHECK(!sim_saw("\"error\""), "%s", sim_log);
    /* a restart by the watchdog must not start the laser */
    sim_reset(5);
    sim.power_up = false;
    instrument_init();
    sim_run(30000);
    CHECK(sim.light_ms == 0 && !sim.pump_on, "started after a restart that was no power-up");
    /* the power comes on, and nobody listens */
    sim_reset(5);
    sim.usb = false;
    sim.signal.per_cm3 = 300;
    sim_run(60000);
    CHECK(sim.enable && sim.leds == 1, "not started, lights %d", sim.leds);
    /* after a fault it stays off, also here */
    sim.sw2 = false;
    sim_run(100);
    sim.sw2 = true;
    int light = sim.light_ms;
    sim_run(60000);
    CHECK(!sim.enable && sim.light_ms < light + 3 && sim.leds & 2, "it started again by itself");
    CHECK(sim_card_file(card_file_number(), file, sizeof file) > 0, "no file");
    printf("%d results in the file\n", lines_in(file, "\"type\":\"result\""));
    CHECK(lines_in(file, "\"type\":\"result\"") >= 3 && strstr(file, "laser off"), "%.500s", file);
    /* a switch that may be stuck: the next power-up doesn't start either */
    sim_reset(6);
    sim_run(30000);
    CHECK(sim.light_ms == 0 && sim.leds & 2, "started although a switch may be stuck");
    sim_lift_cover();
    /* stop within the first seconds */
    sim_reset(7);
    sim_run(2000);
    sim_command("stop");
    sim_run(30000);
    CHECK(sim.light_ms == 0, "stop did not hold it back");
    /* the lights tell when nothing is saved, or not with its time */
    sim_card.there = false;
    sim_reset(8);
    sim_run(40000);
    CHECK(sim.enable && sim.leds & 2, "no card, and no light tells it");
    sim_card.there = true;
    sim_clock = 0;
    sim_reset(9);
    sim_run(40000);
    CHECK(sim.enable && sim.leds & 2, "no time, and no light tells it");
    /* the stored signals were forgotten */
    sim_command("stop");
    sim_run(100);
    sim_command("laser monitor clear");
    sim_command("save");
    sim_reset(10);
    sim_run(30000);
    CHECK(sim.light_ms == 0 && sim_saw("needs the trap photodiode"), "%s", sim_log);
}

/* Closing the cover must never bring light: a start that waits for its air
 * ends when the cover is opened. */
static void opened_early(void)
{
    fresh(5, 20);
    sim_clear();
    sim_command("start");
    sim_run(1000);
    sim_lift_cover();
    for (int i = 0; i < 30000; i++) {
        sim_run(1);
        CHECK(!sim.arm, "the laser was switched on after %d ms", i);
        if (sim.arm)
            break;
    }
    CHECK(sim_saw("opened"), "%.500s", sim_log);
    sim_command("start"); /* a new start works */
    sim_run(25000);
    CHECK(sim_saw("\"counting\""), "%.500s", sim_log);
}

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*f)(void); } part[] = {
        {"measuring", measuring}, {"opened_early", opened_early}, {"noisy", noisy}, {"zero", zero_test}, {"faults", faults}, {"outside", outside}, {"lights", lights}, {"lines", lines}, {"slow_usb", slow_usb},
        {"card", card}, {"card_trouble", card_trouble}, {"busy_stop", busy_stop}, {"clock", clock_time}, {"autostart", autostart},
    };
    int ran = 0;
    for (unsigned i = 0; i < sizeof part / sizeof part[0]; i++)
        if (argc < 2 || !strcmp(argv[1], part[i].name)) {
            part[i].f();
            ran++;
        }
    CHECK(ran > 0, "no such part");
    return CHECKS_DONE();
}

/* The whole Micro, from the start command to concentrations and files on the
 * memory card. */
#include "air.h"
#include "card.h"
#include "check.h"
#include "climate.h"
#include "config.h"
#include "instrument.h"
#include "sim_board.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

int checks_failed;

static config_t good(void)
{
    config_t c;
    config_defaults(&c);
    c.laser = (laser_cfg_t){.ref_ma = 21, .ref_c = 25, .threshold_ma = 11, .light_v = 0.2475f,
                            .slope = 0.0248f, .stray_na = 20};
    c.interval_s = 5;
    return c;
}

static void power_up(uint64_t seed, config_t c)
{
    sim_blank();
    config_seal(&c);
    memcpy(sim.flash, &c, sizeof c);
    sim_reset(seed);
}

/* A Micro that is set up and saved, as after the builder's steps */
static void fresh(uint64_t seed, double per_cm3, double um)
{
    power_up(seed, good());
    sim_lift_cover();
    sim.per_cm3 = per_cm3;
    sim.um = um;
}

static void start(int seconds)
{
    sim_clear();
    sim_command("start");
    for (int i = 0; i < 25000 && !sim_saw("\"counting\""); i++)
        sim_run(1);
    CHECK(sim_saw("\"counting\""), "%.500s", sim_log);
    sim_run(seconds * 1000);
}

/* Wait for the next whole result and keep only that. */
static void one_result(void)
{
    for (int i = 0; i < 2; i++) {
        sim_clear();
        for (int k = 0; k < 9000 && !sim_saw("\"result\""); k++)
            sim_run(1);
    }
    CHECK(sim_saw("\"result\""), "no result");
}

static void list(const char *name, double *to, int n)
{
    char key[40];
    snprintf(key, sizeof key, "\"%s\":[", name);
    char *p = strstr(sim_log, key);
    CHECK(p != NULL, "no %s", name);
    p = p ? strchr(p, '[') + 1 : "";
    for (int i = 0; i < n && *p; i++) {
        to[i] = atof(p);
        p += strcspn(p, ",]") + 1;
    }
}

/* Inlet factor of the class that holds this size */
static double factor(double um)
{
    int b = 0;
    while (b < BINS - 1 && um >= (double)bin_edges_um[b + 1])
        b++;
    return (double)inlet_factor[b];
}

static void measuring(void)
{
    static const double conc[] = {30, 1000, 3000, 20}, um[] = {1.2, 0.5, 0.45, 7};
    static const char *const table[] = {"\"size_table\":\"outdoor air, index 1.50\"",
                                        "\"size_table\":\"polystyrene spheres, index 1.58\""};
    for (int i = 0; i < 4; i++) {
        fresh((uint64_t)i, conc[i], um[i]);
        int spheres = i == 1;
        if (spheres) {
            sim_command("set particles 0");
            sim.kind = PARTICLES_SPHERES;
        }
        start(4);
        double sum = 0, n = 0;
        for (int k = 0; k < 4; k++) {
            one_result();
            sum += sim_value("per_cm3") / factor(um[i]);
            n += conc[i] * sim_value("flow_cm3_s") * sim_value("seconds");
        }
        printf("%4.0f per cm3 of %.2f um: %.1f found, live %.3f, scatter signal %.2f us, smallest %.2f um\n", conc[i],
               um[i], sum / 4, sim_value("live"), sim_value("scatter_us"), sim_value("smallest_um"));
        CHECK_NEAR(sum / 4 / conc[i], 1, 3.5 / sqrt(n) + 0.03);
        CHECK_NEAR(sim_value("flow_cm3_s"), 2.69, 0.001);
        CHECK_NEAR(sim_value("light"), 1, 0.02);
        CHECK_NEAR(sim_value("stray_na"), 20, 4);
        CHECK_NEAR(sim_value("air_c"), 23.0, 0.1);
        CHECK_NEAR(sim_value("board_c"), 31, 0.1);
        CHECK_NEAR(sim_value("pressure_hpa"), 845.3, 0.1);
        CHECK(sim_value("smallest_um") > 0.2 && sim_value("smallest_um") < 0.3 && !sim_saw("too noisy") &&
              !sim_saw("rejected as"), "smallest %g um, noise %g nA", sim_value("smallest_um"),
              sim_value("noise_na"));
        CHECK(sim_saw("size not calibrated") && sim_saw("flow not calibrated") &&
              !sim_saw("supply voltage low") && !sim_saw("pulses lost"), "%s", sim_log);
        CHECK(sim_saw(table[spheres]) && !sim_saw(table[1 - spheres]), "%s", sim_log);
        CHECK(sim.lamp, "light is off");
        sim_command("set particles 1");
        CHECK(sim_saw("stop first"), "table changed while counting");
        sim_command("stop");
        CHECK(!sim.enable && !sim.fan_on, "still running");
        sim_run(10);
        CHECK(!sim.lamp, "light is on");
    }
}

/* Room air: right share in each class, and nothing in filtered air. All three
 * detector signals take part. */
static void room_air(void)
{
    fresh(5, 300, 0);
    sim.largest_um = 36.5f;
    start(4);
    double got[BINS] = {0}, n[BINS] = {0}, volume = 0;
    for (int k = 0; k < 30; k++) {
        one_result();
        list("bin_counts", n, BINS);
        for (int b = 0; b < BINS; b++)
            got[b] += n[b];
        volume += sim_value("flow_cm3_s") * sim_value("seconds") * sim_value("live");
    }
    /* sim_board.c makes sizes with this share above d: (0.25 / d)^2.5. The
     * classes are narrow and heights spread by 25%, so look at groups. */
    static const int group[] = {0, 2, 4, 6, 8, 9, 13};
    for (int g = 0; g < 6; g++) {
        double made, found = 0, a = (double)bin_edges_um[group[g]], b = (double)bin_edges_um[group[g + 1]];
        made = 300 * volume * (pow(0.25 / a, 2.5) - (b > 36 ? 0 : pow(0.25 / b, 2.5)));
        for (int k = group[g]; k < group[g + 1]; k++)
            found += got[k];
        printf("%5.2f to %5.2f um: %6.0f made, %6.0f found\n", a, b, made, found);
        CHECK_NEAR(found, made, 0.2 * made + 4 * sqrt(made) + 1);
    }
    fresh(6, 0, 0);
    start(4);
    double false_counts = 0;
    for (int k = 0; k < 12; k++) {
        one_result();
        list("bin_counts", n, BINS);
        for (int b = 0; b < BINS; b++)
            false_counts += n[b];
    }
    printf("filtered air, 60 s: %.0f counts\n", false_counts);
    CHECK(false_counts < 1.5, "%g false counts", false_counts);
}

/* The length of the scatter signals shows how much air came in. */
static void air(void)
{
    fresh(7, 300, 0.5);
    sim_command("flow 2.4");
    CHECK(sim_saw("needs: start"), "%s", sim_log);
    start(4);
    one_result();
    sim_command("flow 9");
    CHECK(sim_saw("0.5 to 6"), "%s", sim_log);
    sim_clear();
    sim_command("flow 2.69");
    CHECK(sim_saw("\"ok\""), "%s", sim_log);
    static const float wind[] = {1, 0.7f, 0.85f, 1.2f};
    for (int i = 0; i < 4; i++) {
        sim.wind = wind[i];
        sim_run(6000);
        one_result();
        printf("air at %.0f%%: %.2f cm3/s, %.0f per cm3\n", 100 * (double)wind[i], sim_value("flow_cm3_s"),
               sim_value("per_cm3"));
        CHECK_NEAR(sim_value("flow_cm3_s"), 2.69 * (double)wind[i], 0.05 * 2.69);
        CHECK_NEAR(sim_value("per_cm3"), 300, 22);
        CHECK(!sim_saw("flow not calibrated") && !sim_saw("air much too"), "%s", sim_log);
    }
    sim.wind = 0.45f;
    sim_run(6000);
    one_result();
    CHECK(sim_saw("air much too slow"), "%s", sim_log);
    sim.per_cm3 = 0;
    one_result();
    CHECK(!sim_saw("air speed is an old value"), "%s", sim_log);
    sim_run(55000);
    one_result();
    CHECK(sim_saw("air speed is an old value") && sim_value("flow_age_s") >= 60, "%s", sim_log);
    sim_command("flow 2.69");
    CHECK(sim_saw("needs a recent"), "%s", sim_log);
    sim.per_cm3 = 300;
    sim.wind = 1;
    one_result();
    CHECK(!sim_saw("air speed is an old value") && sim_value("flow_age_s") < 1, "%s", sim_log);
    CHECK_NEAR(sim_value("flow_cm3_s"), 2.69, 0.05 * 2.69);
    /* it survives a restart */
    sim_command("stop");
    sim_run(100);
    sim_command("save");
    sim_reset(1);
    sim_command("get");
    CHECK(sim_value("stored_scatter_us") > 4, "%s", sim_log);
    /* hardly any particles: say so, and use the stored flow */
    sim.per_cm3 = 1;
    sim.um = 0.5;
    start(4);
    one_result();
    CHECK(sim_saw("air speed not known yet") && sim_saw("\"flow_age_s\":null"), "%s", sim_log);
    CHECK_NEAR(sim_value("flow_cm3_s"), 2.69, 0.001);
}

/* Less light in a hot instrument must not shift the sizes. */
static void warm_sizes(void)
{
    fresh(9, 200, 0.95);
    start(1);
    for (int c = 26; c <= 52; c++) {
        sim.laser_c = (float)c;
        sim_run(3000);
    }
    sim_run(20000);
    one_result();
    printf("at 52 C: light %.0f%% of the stored; found %.0f per cm3\n", 100 * sim_value("light"),
           sim_value("per_cm3"));
    CHECK(sim_saw("less laser light") && sim_value("light") < 0.8, "%s", sim_log);
    CHECK_NEAR(sim_value("per_cm3"), 200, 20);
    double n[BINS], all = 0;
    list("bin_counts", n, BINS);
    for (int b = 0; b < BINS; b++)
        all += n[b];
    CHECK(n[3] + n[4] + n[5] > 0.95 * all, "0.95 um particles in other classes: %s", sim_log);
}

static char file[1 << 20];
static int lines_in(const char *text, const char *with)
{
    int n = 0;
    for (const char *p = text; (p = strstr(p, with)); p++)
        n++;
    return n;
}

static void card(void)
{
    for (int kind = 0; kind < 3; kind++) {
        sim_card = (sim_card_t){.there = true, .old = kind == 2, .busy_ms = kind == 1 ? 180 : 2};
        sim_card_format(kind != 1, 0);
        fresh((uint64_t)kind, 1000, 0.5);
        sim_command("time 1800000000");
        start(1);
        int results = 0;
        double sum = 0;
        for (int i = 0; i < 60; i++) {
            sim_clear();
            sim_run(1000);
            if (sim_saw("\"result\"")) {
                results++;
                sum += sim_value("per_cm3");
                CHECK(!sim_saw("pulses lost") && !sim_saw("memory card does not"), "%s", sim_log);
                CHECK_NEAR(sim_value("unix_s"), 1.8e9 + sim.ms / 1000.0, 2);
            }
        }
        sim_command("stop");
        sim_run(12000);
        int size = sim_card_file(1, file, sizeof file);
        printf("%s card, %3d ms per write: %d bytes, %d results, %.0f per cm3, %d writes, %d reads\n",
               kind == 2 ? "old" : "new", sim_card.busy_ms, size, results, sum / results, sim_card.writes,
               sim_card.reads);
        CHECK(lines_in(file, "\"type\":\"result\"") == results && results >= 11, "%d in the file, %d sent",
              lines_in(file, "\"type\":\"result\""), results);
        CHECK(strstr(file, "stopped by command") && strstr(file, "time set") && strstr(file, "\"unix_s\":18000000"),
              "%.300s", file);
        CHECK(size > 0 && file[size - 1] == '\n', "the last line is cut");
        CHECK(!strchr(file, 'P') || !strstr(file, "\nP,"), "pulses went to the card");
        CHECK_NEAR(sum / results, 1000, 40);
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

/* Air sensors: cold, warm, broken, and a board that gets too hot */
static void climate(void)
{
    float t, p;
    uint8_t cold[6] = {0, 0x80, 0xF6, 0, 0, 0x61}; /* -9.5 C, 99328 Pa */
    CHECK(bmp581_parse(cold, &t, &p) && t < -9.49f && t > -9.51f && p > 99327 && p < 99329, "%g C, %g Pa", (double)t, (double)p);
    uint8_t none[6] = {0x7F, 0x7F, 0x7F, 0x7F, 0x7F, 0x7F}, zero[6] = {0}, ones[6] = {255, 255, 255, 255, 255, 255};
    CHECK(!bmp581_parse(none, &t, &p) && !bmp581_parse(zero, &t, &p) && !bmp581_parse(ones, &t, &p), "no reading was taken for one");
    CHECK_NEAR(thermistor_c(0.5f), 25, 0.01);
    CHECK_NEAR(thermistor_c(47.0f / (47.0f + 4.75f)), 85, 1.5); /* 4.75k at 85 C, data sheet */

    sim_card = (sim_card_t){.there = true, .busy_ms = 2};
    sim_card_format(true, 0);
    config_t c = good();
    c.interval_s = 1;
    power_up(31, c);
    sim_lift_cover();
    sim.per_cm3 = 300, sim.um = 0.5;
    sim.air_c = -5, sim.board_c = 4;
    start(3);
    one_result();
    CHECK_NEAR(sim_value("air_c"), -5, 0.1);
    int writes = sim_card.writes;
    sim_run(30000);
    int often = sim_card.writes - writes;

    sim.air_c = 45, sim.board_c = 76;
    sim_run(15000);
    one_result();
    CHECK(sim_saw("too hot") && sim.lamp, "%s", sim_log);
    int bursts = 0, last_ms = -99999, shortest = 99999;
    for (int i = 0; i < 40000; i++) {
        writes = sim_card.writes;
        sim_run(1);
        if (sim_card.writes == writes)
            continue;
        int gap = (int)sim.ms - last_ms;
        if (gap > 500) {
            bursts++;
            if (last_ms > 0 && gap < shortest)
                shortest = gap;
        }
        last_ms = (int)sim.ms;
    }
    printf("cool: %d blocks written in 30 s; too hot: %d times in 40 s, at least %.1f s apart\n", often, bursts, shortest / 1000.0);
    CHECK(shortest >= 5000 && bursts <= 8, "written too often");
    sim.board_c = 71;
    sim_run(3000);
    one_result();
    CHECK(sim_saw("too hot"), "%s", sim_log);
    sim.board_c = 69;
    sim_run(3000);
    one_result();
    CHECK(!sim_saw("too hot") && !sim_saw("does not take data"), "%s", sim_log);

    /* one part fails after the other: the counting goes on */
    sim.thermistor = false;
    sim_run(2000);
    one_result();
    CHECK(sim_saw("\"air_c\":null") && !sim_saw("\"pressure_hpa\":null") && sim_saw("a sensor does not answer"), "%s", sim_log);
    sim.thermistor = true;
    sim.air_sensor = false;
    sim_run(2000);
    one_result();
    CHECK(sim_saw("\"air_c\":null") && sim_saw("\"pressure_hpa\":null") && sim_saw("a sensor does not answer") && sim.lamp, "%s", sim_log);
}

static void card_trouble(void)
{
    /* no card: say it once in the status, and measure */
    sim_card = (sim_card_t){0};
    sim_card_format(true, 0);
    fresh(1, 300, 0.5);
    start(4);
    one_result();
    CHECK(!sim_saw("memory card"), "%s", sim_log);
    sim_command("status");
    CHECK(sim_saw("\"card\":\"none\""), "%s", sim_log);
    /* a card is put in while it runs */
    sim_card.there = true;
    sim_card.busy_ms = 2;
    sim_card_plug();
    sim_clear();
    sim_run(12000);
    CHECK(sim_saw("\"memory card\",\"message\":\"ready\""), "%s", sim_log);
    /* single wrong bits and refused writes are tried again */
    sim_card.bad_reads = 1;
    sim_run(5000);
    sim_card.bad_writes = 1;
    sim_run(20000);
    CHECK(card_state() == CARD_READY, "%s", card_state_text(card_state()));
    /* pulled out while it runs */
    int stops = lines_in(sim_log, "laser off");
    sim_clear();
    sim_card.there = false;
    sim_run(15000);
    CHECK(sim_saw("stopped working") && sim_saw("does not take data") && !sim_saw("pulses lost"), "%s", sim_log);
    CHECK(sim.enable && stops == 0, "the laser went off");
    /* and in again: a new file, and the old one still has its results */
    sim_card.there = true;
    sim_card_plug();
    sim_clear();
    sim_run(25000);
    CHECK(sim_saw("\"ready\"") && card_file_number() == 2, "%s", sim_log);
    CHECK(sim_card_file(1, file, sizeof file) > 3000 && strstr(file, "\"result\""), "first file lost");
    /* a card that hangs: half a second for each try, and counting goes on */
    sim_card.dead = true;
    sim_clear();
    sim_run(30000);
    CHECK(sim_saw("stopped working") && !sim_saw("pulses lost"), "%s", sim_log);
    sim_card.dead = false;
    sim_command("stop");
    /* a full card */
    sim_card_format(true, 20);
    fresh(2, 300, 0.5);
    start(4);
    sim_run(90000);
    CHECK(sim_saw("\"memory card\",\"message\":\"full\""), "%.600s", sim_log);
    one_result();
    CHECK(sim_saw("does not take data"), "%s", sim_log);
    /* one that is not formatted */
    sim_card_format(true, -1);
    fresh(3, 300, 0.5);
    sim_run(12000);
    CHECK(card_state() == CARD_NONE, "%s", card_state_text(card_state()));
    sim_run(100);
}

static int busy_line, busy_ms, busy_waits;

static void type_while_busy(void)
{
    static const char *const lines[] = {"start", "stop", "status"};
    busy_ms += sim.enable;
    if (++busy_waits < 100 || busy_line == 3 || !instrument_busy_room())
        return;
    instrument_busy_command(lines[busy_line], PORT_USB);
    if (busy_line == 1)
        CHECK(!sim.enable, "laser still on after a stop");
    busy_line++;
}

/* A stop works at once also while a slow card is being written to. */
static void busy_stop(void)
{
    sim_card = (sim_card_t){.there = true, .busy_ms = 450};
    sim_card_format(true, 0);
    fresh(13, 300, 0.5);
    start(5);
    busy_line = busy_ms = busy_waits = 0;
    sim_clear();
    sim_in_card_wait = type_while_busy;
    sim_run(12000);
    sim_in_card_wait = NULL;
    CHECK(busy_line == 3 && busy_ms < 110, "%d lines, laser on for %d ms", busy_line, busy_ms);
    CHECK(!sim.enable && sim_saw("\"type\":\"status\"") && sim_saw("\"state\":\"idle\""), "%s", sim_log);
    sim_run(20000);
    CHECK(!sim.enable && !sim_saw("measurement stopped"), "%s", sim_log);
}

/* The clock keeps the time while the power is off. */
static void clock_time(void)
{
    sim_clock = 0;
    sim_card = (sim_card_t){.there = true, .busy_ms = 2};
    sim_card_format(true, 0);
    fresh(14, 300, 0.5);
    start(4);
    one_result();
    CHECK(sim_saw("clock not set") && sim_saw("\"unix_s\":null") && sim_saw("\"utc\":\"\""), "%s", sim_log);
    static const char *const wrong[] = {"time", "time 12", "time -1", "time 1800000000x", "time 5000000000", "time now"};
    for (int i = 0; i < 6; i++) {
        sim_command(wrong[i]);
        CHECK(sim_clock == 0, "%s was taken", wrong[i]);
    }
    sim_command("time 1800000000");
    one_result();
    CHECK(!sim_saw("clock not set") && sim_saw("\"utc\":\"2027-01-15T08:00:"), "%s", sim_log);
    /* two days without power */
    sim_clock += 2 * 86400;
    sim_reset(1);
    sim_command("status");
    CHECK(sim_saw("\"utc\":\"2027-01-17T08:00:"), "%s", sim_log);
    /* the battery was empty, and the crystal is broken: it still measures */
    sim_clock = 0;
    sim_reset(1);
    sim.crystal = false;
    sim_clear();
    sim_command("time 1800000000");
    CHECK(sim_saw("the clock does not run"), "%s", sim_log);
    start(4);
    one_result();
    CHECK(sim_saw("clock not set"), "%s", sim_log);
}

/* Measuring without a computer */
static void autostart(void)
{
    sim_card = (sim_card_t){.there = true, .busy_ms = 2};
    sim_card_format(true, 0);
    fresh(4, 300, 0.5);
    sim_command("set autostart 1");
    sim_command("save");
    /* a restart by the watchdog must not start the laser */
    sim_reset(5);
    sim.power_up = false;
    instrument_init();
    sim_run(30000);
    CHECK(sim.light_ms == 0, "started after a restart that was no power-up");
    /* the power comes on, and nobody listens */
    sim_reset(5);
    sim.listening = 0;
    sim.per_cm3 = 300;
    sim.um = 0.5;
    sim_run(60000);
    CHECK(sim.enable, "not started");
    /* after a fault it stays off, also here */
    sim.rear = false;
    sim_run(100);
    sim.rear = true;
    int light = sim.light_ms;
    sim_run(60000);
    CHECK(!sim.enable && sim.light_ms < light + 3, "it started again by itself");
    CHECK(sim_card_file(card_file_number(), file, sizeof file) > 0, "no file");
    printf("%d results in the file, then: %.200s\n", lines_in(file, "\"type\":\"result\""),
           strstr(file, "laser off") ? strstr(file, "laser off") : "nothing");
    CHECK(lines_in(file, "\"type\":\"result\"") >= 6 && strstr(file, "a switch opened"), "%.500s", file);
    /* a switch that may be stuck: the next power-up doesn't start either */
    sim_reset(6);
    sim_run(30000);
    CHECK(sim.light_ms == 0, "started although a switch may be stuck");
    CHECK(sim_saw("a switch is stuck"), "%s", sim_log);
    /* stop within the first seconds */
    sim_lift_cover();
    sim_reset(7);
    sim_run(2000);
    sim_command("stop");
    sim_run(30000);
    CHECK(sim.light_ms == 0, "stop did not hold it back");
    /* the loop is open: closing it later must not start the laser */
    sim_reset(7);
    sim.loop = false;
    sim_run(20000);
    CHECK(sim_saw("loop is open"), "%s", sim_log);
    sim.loop = true;
    sim_run(30000);
    CHECK(sim.light_ms == 0, "closing the loop started it");
    sim_command("start");
    sim_run(15000);
    CHECK(sim.enable, "a command should: %s", sim_log);
    sim.loop = false;
    sim_run(100);
    sim.loop = true;
    int before = sim.light_ms;
    sim_run(30000);
    CHECK(sim.light_ms == before && !sim.enable, "it started again by itself");
    /* no light stored */
    config_t c = good();
    c.laser.ref_ma = 0;
    c.autostart = 1;
    power_up(8, c);
    sim_run(30000);
    CHECK(sim.light_ms == 0 && sim_saw("no light stored"), "%s", sim_log);
}

/* Commands from either port, answers to that port, results to both */
static void two_ports(void)
{
    sim_card = (sim_card_t){0};
    fresh(10, 300, 1.2);
    sim_clear();
    sim_command_from("status", PORT_SERIAL);
    CHECK(sim_bytes(PORT_SERIAL) > 100 && sim_bytes(PORT_USB) == 0, "status went to both");
    sim_clear();
    sim_command_from("status", PORT_USB);
    CHECK(sim_bytes(PORT_USB) > 100 && sim_bytes(PORT_SERIAL) == 0, "status went to both");
    start(3);
    one_result();
    CHECK(sim_bytes(PORT_USB) == sim_bytes(PORT_SERIAL) && sim_bytes(PORT_USB) > 500, "%d %d",
          sim_bytes(PORT_USB), sim_bytes(PORT_SERIAL));
    printf("result line: %d characters\n", sim_bytes(PORT_USB));
    /* real speeds: 11.5 bytes per ms on the serial lines */
    sim.rate[0] = 11;
    sim.rate[1] = 600;
    sim_command_from("pulses raw", PORT_USB);
    sim_run(6000);
    sim_clear();
    sim_run(5500);
    CHECK(sim_saw("\nP,") && sim_saw("\"result\""), "%.500s", sim_log);
    CHECK(sim_bytes(PORT_USB) > 20 * sim_bytes(PORT_SERIAL), "pulses on the serial lines too");
    CHECK_NEAR(sim_value("results_lost"), 0, 0);
    /* on the slow port pulses are dropped, results are not */
    sim_command_from("pulses raw", PORT_SERIAL);
    sim_run(6000);
    sim_clear();
    sim_run(10500);
    CHECK(sim_saw("not every pulse was sent") && sim_saw("\"result\""), "%.500s", sim_log);
    CHECK_NEAR(sim_value("results_lost"), 0, 0);
    /* nobody on USB, or nobody at all */
    sim.listening = PORT_SERIAL;
    sim_command_from("pulses off", PORT_SERIAL);
    one_result();
    sim.listening = 0;
    sim_run(20000);
    sim.listening = PORT_SERIAL | PORT_USB;
    one_result();
    CHECK_NEAR(sim_value("results_lost"), 0, 0);
    /* burst */
    sim_command("stop");
    sim_run(50);
    sim_clear();
    sim_command_from("burst", PORT_USB);
    sim_run(300);
    CHECK(sim_saw("B,1984,") && sim_saw("burst done"), "%.300s", sim_log);
    sim_command("time 5");
    CHECK(sim_saw("seconds since 1970"), "%s", sim_log);
}

/* The longest lines must fit. */
static void lines(void)
{
    sim_card = (sim_card_t){0};
    fresh(11, 20000, 0);
    sim_command("set interval 100");
    sim_command("time 1800000000");
    start(2);
    for (int c = 26; c <= 54; c++) {
        sim.laser_c = (float)c;
        sim_run(1000);
    }
    sim.supply_v = 4.3f;
    sim_run(80000);
    sim_clear();
    sim_run(100000);
    char *p = strstr(sim_log, "{\"type\":\"result\"");
    CHECK(p != NULL, "no result");
    if (p)
        printf("longest result: %d of %d characters\n", (int)strcspn(p, "\n"), REPORT_MAX);
    CHECK(p && strcspn(p, "\n") + 200 < 2400, "a result needs more than the kept room");
    sim_command("status");
    sim_command("get");
    sim_command("help");
    CHECK(!sim_saw("report too long"), "a report did not fit");
    static const char *const bad[] = {"x", "set", "set nothing 5", "set sigma", "set sigma 6x", "set sigma 100",
                                      "laser", "laser test", "time", "flow", "time x", "set autostart 2",
                                      "burst burst burst burst burst burst"};
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++)
        sim_command(bad[i]);
}

/* Settings: kept, damaged, or from another version */
static void memory(void)
{
    fresh(12, 0, 0);
    sim_command("set sigma 7");
    sim_command("save");
    sim_reset(1);
    sim_command("get");
    CHECK_NEAR(sim_value("sigma"), 7, 0);
    CHECK_NEAR(sim_value("stored_ma"), 21, 0.01);
    for (int i = 0; i < (int)sizeof(config_t); i++) {
        sim.flash[i] ^= 0x10;
        sim_reset(1);
        sim_command("get");
        CHECK_NEAR(sim_value("sigma"), 5.8, 0.001);
        CHECK(sim_value("stored_ma") == 0, "damage in byte %d not seen", i);
        sim.flash[i] ^= 0x10;
    }
    config_t c;
    CHECK(config_load(&c, sim.flash), "the copy is good again");
    /* a good checksum does not make a value right */
    static const float ma[] = {40, 5, 26, 12};
    for (int i = 0; i < 4; i++) {
        c = good();
        c.laser.ref_ma = ma[i];
        config_seal(&c);
        CHECK(!config_load(&c, &c), "a current of %g mA was taken", (double)ma[i]);
    }
    sim_reset(1);
    sim_command("defaults");
    sim_clear();
    sim_command("start");
    CHECK(sim_saw("no light stored"), "%s", sim_log);
}

/* Closing the cover must never bring light: a start that waits for its air
 * ends when the cover is opened. */
static void opened_early(void)
{
    fresh(5, 30, 1.2);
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
        {"measuring", measuring}, {"opened_early", opened_early}, {"room_air", room_air}, {"air", air}, {"warm_sizes", warm_sizes},
        {"climate", climate}, {"card", card}, {"card_trouble", card_trouble},
        {"busy_stop", busy_stop}, {"clock", clock_time}, {"autostart", autostart},
        {"two_ports", two_ports}, {"lines", lines}, {"memory", memory},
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

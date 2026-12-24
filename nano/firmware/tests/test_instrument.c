/* The whole Nano, from the start command to concentrations. */
#include "check.h"
#include "config.h"
#include "fan.h"
#include "instrument.h"
#include "mass.h"
#include "sim_board.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

int checks_failed;

/* A Nano that is set up and saved, as after the builder's steps */
static void fresh(uint64_t seed, double per_cm3, double um)
{
    sim_blank();
    config_t c;
    config_defaults(&c);
    c.laser = (laser_cfg_t){.ohm = 1083, .ref_ma = 23.5f, .ref_c = 25, .threshold_ma = 18.5f,
                            .light_v = 1.6f, .slope = 0.32f, .stray_na = 29};
    c.interval_s = 5;
    config_seal(&c);
    memcpy(sim.flash, &c, sizeof c);
    sim_reset(seed);
    sim_lift_lid();
    sim.signal.per_cm3 = per_cm3;
    sim.signal.um = um;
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

static void measuring(void)
{
    static const double conc[] = {30, 1000}, um[] = {1.2, 0.5};
    static const char *const table[] = {"\"size_table\":\"outdoor air, index 1.50\"",
                                        "\"size_table\":\"polystyrene spheres, index 1.59\""};
    for (int i = 0; i < 2; i++) {
        fresh((uint64_t)i, conc[i], um[i]);
        if (i == 1) {
            sim_command("set particles 0");
            sim.signal.kind = PARTICLES_SPHERES;
        }
        start(25);
        double sum = 0, n = 0;
        for (int k = 0; k < 4; k++) {
            one_result();
            sum += sim_value("per_cm3");
            n += conc[i] * sim_value("volume_cm3");
        }
        printf("%4.0f per cm3 of %.1f um: %.1f found, live %.3f, air %.3f m/s (really %.3f), width %.1f us\n",
               conc[i], um[i], sum / 4, sim_value("live"), sim_value("air_speed"), (double)sim.speed,
               sim_value("width_us"));
        CHECK_NEAR(sum / 4 / conc[i], 1, 3.5 / sqrt(n) + 0.02);
        CHECK_NEAR(sim_value("air_speed"), sim.speed, 0.04);
        CHECK_NEAR(sim_value("air_speed"), 1.1, 0.06);
        CHECK_NEAR(sim_value("volume_cm3"), 5 * 0.311, 0.1);
        CHECK_NEAR(sim_value("light"), 1, 0.02);
        CHECK_NEAR(sim_value("stray_na"), 29, 4);
        CHECK(sim_value("smallest_um") > 0.2 && sim_value("smallest_um") < 0.35 &&
              !sim_saw("too noisy") && !sim_saw("rejected as"), "smallest %g um, noise %g nA",
              sim_value("smallest_um"), sim_value("noise_na"));
        CHECK(sim_saw("size not calibrated") && !sim_saw("supply voltage low") &&
              !sim_saw("off target") && !sim_saw("not known yet"), "%s", sim_log);
        CHECK(sim_saw(table[i]) && !sim_saw(table[1 - i]), "%s", sim_log);
        CHECK(sim.lamp, "light is off");
        sim_command("set particles 1");
        CHECK(sim_saw("stop first"), "table changed while counting");
        sim_command("stop");
        CHECK(sim.line != LINE_HIGH && !sim.fan_on, "still running");
        sim_run(10);
        CHECK(!sim.lamp, "light is on");
    }
}

/* Room air: right share in each class, and nothing in filtered air */
static void room_air(void)
{
    fresh(5, 300, 0);
    start(25);
    double got[BINS] = {0}, volume = 0;
    for (int k = 0; k < 12; k++) {
        one_result();
        char *p = strstr(sim_log, "\"bin_counts\":[");
        p = strchr(p, '[') + 1;
        for (int b = 0; b < BINS; b++, p = strchr(p, ',') + 1)
            got[b] += atof(p);
        volume += sim_value("volume_cm3") * sim_value("live");
    }
    /* signal.c makes sizes with this share above d: (0.20 / d)^2.5 */
    for (int b = 0; b < BINS; b++) {
        double lo = pow(0.20 / (double)bin_edges_um[b], 2.5), hi = pow(0.20 / (double)bin_edges_um[b + 1], 2.5);
        double want = 300 * volume * (lo - hi);
        printf("%4.2f to %5.2f um: %6.0f made, %6.0f found\n", (double)bin_edges_um[b],
               (double)bin_edges_um[b + 1], want, got[b]);
        CHECK_NEAR(got[b], want, 0.15 * want + 4 * sqrt(want) + 1);
    }
    fresh(6, 0, 0);
    start(5);
    double false_counts = 0;
    for (int k = 0; k < 12; k++) {
        one_result();
        false_counts += sim_value("per_cm3") * sim_value("volume_cm3");
    }
    printf("filtered air, 60 s: %.0f counts\n", false_counts);
    CHECK(false_counts < 1.5, "%g false counts", false_counts);
    CHECK(sim_saw("air speed not known yet"), "%s", sim_log);
}

/* The scatter signals are the only measure of the air speed. */
static void air(void)
{
    static const float gain[] = {0.51f, 0.64f, 0.99f};
    for (int i = 0; i < 3; i++) {
        fresh(7, 200, 1.2);
        sim.fan_gain = gain[i];
        start(60);
        one_result();
        printf("fan that gives %.0f%%: %.2f V, %.3f m/s, reported %.3f\n", (double)gain[i] * 100 / 0.71,
               (double)sim.fan_v, (double)sim.speed, sim_value("air_speed"));
        CHECK_NEAR(sim.speed, 1.1, 0.06);
    }
    /* a blocked inlet */
    sim.fan_gain = 0.28f;
    sim_run(90000);
    one_result();
    CHECK(sim_saw("is the inlet blocked"), "%s", sim_log);
    /* large particles cross faster than the air: the fan must not follow them */
    fresh(9, 200, 6);
    start(60);
    one_result();
    CHECK(sim_saw("air speed not known yet") && sim.fan_v == FAN_START_V, "fan at %g V", (double)sim.fan_v);
    /* light 20% thicker than assumed: one reading of a flow meter corrects it */
    fresh(8, 200, 1.2);
    sim.sheet_um = 25.2f;
    start(60);
    one_result();
    double ratio = sim.speed / sim_value("air_speed");
    sim_command("stop");
    sim_run(100);
    char c[40];
    snprintf(c, sizeof c, "set sheet_um %.2f", 21 * ratio);
    sim_command(c);
    start(60);
    one_result();
    CHECK_NEAR(sim_value("air_speed"), sim.speed, 0.03);
    CHECK_NEAR(sim.speed, 1.1, 0.05);
    /* A fan that stops, or never starts, gives no speed signal. The results must say so. */
    for (int k = 0; k < 2; k++) {
        sim.fan_turns = false;
        if (k) {
            sim_command("stop");
            sim_run(5000);
            start(60);
        }
        sim_run(90000);
        one_result();
        printf("stuck fan: %.2f V, speed %g, %s\n", (double)sim.fan_v, sim_value("air_speed"),
               strstr(sim_log, "\"warnings\""));
        CHECK(sim_saw("is the fan stuck"), "%s", sim_log);
    }
    sim.fan_turns = true;
    sim_command("stop");
    sim_run(5000);
    /* the air gets clean while it measures: the last speed is kept, and called old */
    start(60);
    sim.signal.per_cm3 = 0;
    sim_run(75000);
    one_result();
    CHECK(sim_saw("air speed is an old value"), "%s", sim_log);
    CHECK_NEAR(sim_value("air_speed"), 1.1, 0.06);
    sim_command("stop");
    sim_run(5000);
    /* It starts at full voltage for 1 s, enough for a fan that needs 4 V, and only then slows down. */
    sim_command("start");
    CHECK(sim.fan_v == FAN_MAX_V, "starts with %g V", (double)sim.fan_v);
    sim_run(900);
    CHECK(sim.fan_v == FAN_MAX_V && sim.fan_moving, "%g V after 0.9 s", (double)sim.fan_v);
    sim_run(250);
    CHECK(sim.fan_v == FAN_START_V && sim.fan_moving, "%g V after 1.15 s", (double)sim.fan_v);
    sim_command("stop");
    CHECK(sim.fan_v == 0, "still on");
    sim_run(5000);
    sim_command("fan on");
    CHECK(sim.fan_v == FAN_MAX_V, "fan on: %g V", (double)sim.fan_v);
    sim_run(1200);
    sim_command("status");
    CHECK_NEAR(sim_value("fan_v"), FAN_START_V, 0.01);
    sim_command("fan off");
    CHECK(sim.fan_v == 0, "still on");
    /* a fault blinks */
    start(1);
    sim.samples_stop = true;
    sim_run(1000);
    CHECK(sim.line != LINE_HIGH, "%.500s", sim_log);
    int blinks = 0;
    for (int k = 0; k < 4000; k++) {
        bool was = sim.lamp;
        sim_run(1);
        blinks += was != sim.lamp;
    }
    CHECK(blinks > 5, "a fault must blink");
}

/* Less light in a hot module must not shift the sizes. */
static void warm_sizes(void)
{
    fresh(9, 200, 1.2);
    start(1);
    for (int c = 26; c <= 58; c++) {
        sim.laser_c = (float)c;
        sim_run(6000);
    }
    sim_run(20000);
    one_result();
    printf("at 58 C: light %.2f, %.0f%% of the stored; found %.0f per cm3\n", (double)sim.mw / 5,
           100 * sim_value("light"), sim_value("per_cm3"));
    CHECK(sim_saw("less laser light"), "%s", sim_log);
    CHECK_NEAR(sim_value("per_cm3"), 200, 45);
    char *p = strchr(strstr(sim_log, "\"bin_counts\":["), '[') + 1;
    double n[BINS], all = 0;
    for (int b = 0; b < BINS; b++, p = strchr(p, ',') + 1)
        all += n[b] = atof(p);
    CHECK(n[1] > 0.9 * all, "1.2 um particles in other classes: %s", sim_log);
}

/* PM1, PM2.5 and PM10 of particles that are all of one size */
static void mass(void)
{
    /* um, the shares of the mass in PM1, PM2.5 and PM10, for 1.65 g/cm3, and
     * the share that the inlet lets through */
    static const double t[][5] = {
        {0.38, 0.997, 1, 1, 0.92}, {1.2, 0.030, 0.981, 1, 0.913}, {3, 0, 0.030, 0.978, 0.855}, {8, 0, 0, 0.473, 0.51}};
    for (int i = 0; i < 4; i++) {
        double per = i < 2 ? 500 : 50;
        fresh((uint64_t)i, 500, 1.2); /* to learn the air speed: large particles don't show it */
        sim_command("set interval 60");
        start(70);
        sim.signal.um = t[i][0];
        sim.signal.per_cm3 = per;
        sim_run(52000); /* the second result is still mixed */
        sim_clear();
        sim_run(60000);
        double all = per * 3.14159 / 6 * 1.65 * pow(t[i][0], 3) / t[i][4];
        printf("%.1f um, %.0f ug/m3: PM1 %.1f, PM2.5 %.1f, PM10 %.1f +- %.1f\n", t[i][0], all, sim_value("pm1"),
               sim_value("pm2_5"), sim_value("pm10"), sim_value("pm10_error"));
        double slack = i == 0 ? 0.25 : 0.15; /* a small error in height is a large one in mass */
        CHECK_NEAR(sim_value("pm1") / all, t[i][1], slack);
        CHECK_NEAR(sim_value("pm2_5") / all, t[i][2], slack);
        CHECK_NEAR(sim_value("pm10") / all, t[i][3], slack);
        CHECK_NEAR(sim_value("hour_minutes"), 3, 0.1);
    }
    /* lighter particles, and as much mass unseen as PM1 */
    fresh(1, 500, 1.2);
    sim_command("set unseen_mass 1");
    sim_command("set density 0.5");
    start(110);
    one_result();
    double all = 500 * 3.14159 / 6 * 0.5 * pow(1.2, 3) / 0.92;
    CHECK_NEAR(sim_value("pm1_hour") / all, 2 * 0.788, 0.2);
    CHECK_NEAR(sim_value("pm10_hour") / all, 1 + 0.788, 0.2);
    /* the error of a mean of few particles: n equal ones give 1 / sqrt(n) */
    mass_t m = {.cm3 = 100};
    for (int k = 0; k < 16; k++)
        mass_add(&m, 4, 1.65f, 1);
    CHECK_NEAR(mass_error(&m) / (m.pm10 / m.cm3), 0.25, 1e-3);
    /* 70 minutes of 10, then 30 of 70: the last hour has half of each */
    hour_t h;
    mass_t sum;
    hour_clear(&h);
    for (int k = 0; k < 600; k++) {
        mass_t one = {.pm10 = k < 420 ? 10 : 70, .cm3 = 1};
        hour_add(&h, &one, 10);
        if (k == 5)
            CHECK_NEAR(hour_sum(&h, &sum), 60, 0.1);
    }
    float s = hour_sum(&h, &sum);
    printf("the last %.0f minutes: %.1f, wanted 40\n", (double)s / 60, (double)(sum.pm10 / sum.cm3));
    CHECK(s >= 3600 && s <= 3900, "%g s", (double)s);
    CHECK_NEAR(sum.pm10 / sum.cm3, 40, 1.5);
    /* results that take an hour each: only the last one */
    hour_clear(&h);
    for (int k = 0; k < 5; k++) {
        mass_t one = {.pm10 = (float)k, .cm3 = 1};
        hour_add(&h, &one, 3600);
    }
    CHECK_NEAR(hour_sum(&h, &sum), 3600, 0.1);
    CHECK_NEAR(sum.pm10, 4, 1e-3);
}

/* Commands from either port, answers to that port, results to both */
static void two_ports(void)
{
    fresh(10, 500, 1.2);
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
    printf("result line: %d characters\n", sim_bytes(PORT_USB) / 1);
    /* real speeds: 11.5 bytes per ms on the serial lines */
    sim.rate[0] = 11;
    sim.rate[1] = 600;
    sim_command_from("pulses raw", PORT_USB);
    sim_run(6000);
    sim_clear();
    sim_run(5000);
    CHECK(sim_saw("\nP,") && sim_saw("\"result\""), "%.500s", sim_log);
    CHECK(sim_bytes(PORT_USB) > 20 * sim_bytes(PORT_SERIAL), "pulses on the serial lines too");
    CHECK(!sim_saw("not every pulse"), "USB kept no pace");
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
    sim.listening = PORT_BOTH;
    one_result();
    CHECK_NEAR(sim_value("results_lost"), 0, 0);
    /* burst */
    sim_command("stop");
    sim_run(50);
    sim_clear();
    sim_command_from("burst", PORT_USB);
    sim_run(300);
    CHECK(sim_saw("B,960,") && sim_saw("burst done"), "%.300s", sim_log);
}

/* The longest lines must fit. */
static void lines(void)
{
    fresh(11, 20000, 0);
    sim_command("set interval 100");
    start(60);
    for (int c = 26; c <= 57; c++) {
        sim.laser_c = (float)c;
        sim_run(3000);
    }
    sim.supply_v = 4.3f;
    sim.fan_gain = 0.28f;
    sim_run(60000);
    sim_clear();
    sim_run(100000);
    char *p = strstr(sim_log, "{\"type\":\"result\"");
    CHECK(p != NULL, "no result");
    if (p)
        printf("longest result: %d of %d characters\n", (int)strcspn(p, "\n"), REPORT_MAX);
    CHECK(p && strcspn(p, "\n") + 60 < 1300, "a result needs more than the kept room");
    sim_command("status");
    sim_command("get");
    sim_command("help");
    CHECK(!sim_saw("report too long"), "a report did not fit");
    static const char *const bad[] = {"x", "set", "set nothing 5", "set sigma", "set sigma 6x",
                                      "set sigma 100", "laser", "laser test", "burst burst burst burst burst burst"};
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
    CHECK_NEAR(sim_value("stored_ma"), 23.5, 0.01);
    for (int i = 0; i < (int)sizeof(config_t); i++) {
        sim.flash[i] ^= 0x10;
        sim_reset(1);
        sim_command("get");
        CHECK(sim_value("sigma") == 6 && sim_value("stored_ma") == 0, "damage in byte %d not seen", i);
        sim.flash[i] ^= 0x10;
    }
    config_t c;
    CHECK(config_load(&c, sim.flash), "the copy is good again");
    c.laser.ref_ma = 40; /* a good checksum does not make a value right */
    config_seal(&c);
    CHECK(!config_load(&c, &c), "a current of 40 mA was taken");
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
    sim_lift_lid();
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
        {"two_ports", two_ports}, {"lines", lines}, {"mass", mass}, {"memory", memory},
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

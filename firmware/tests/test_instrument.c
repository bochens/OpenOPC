/* The whole instrument, from the start command to concentrations. */
#include "check.h"
#include "sim_board.h"
#include <math.h>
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
        /* every simulated particle is larger than 0.25 um */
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

/* Noise raises the threshold by itself. The result must then say that small
 * particles are missed, and not just show a lower count. */
static void noisy(void)
{
    static const struct { double flicker, hum; const char *warning; } t[] = {
        {0, 2, "too noisy"}, {0.03, 0, "rejected as too short"},
    };
    for (int i = 0; i < 2; i++) {
        fresh(10, 100);
        sim.signal.flicker = t[i].flicker;
        sim.signal.hum_na = t[i].hum;
        sim_command("start");
        sim_run(22000);
        sim_clear();
        sim_run(5200);
        printf("flicker %g, hum %g nA: smallest %.2f um, %.1f of 100 per cm3 counted\n",
               t[i].flicker, t[i].hum, sim_value("smallest_um"), sim_value("per_cm3"));
        CHECK(sim_saw(t[i].warning), "%s", sim_log);
    }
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
    sim_run(100);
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
    CHECK(sim_saw("\"state\":\"counting\"") && sim_saw("\"flow_r1\":69") &&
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

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*f)(void); } part[] = {
        {"measuring", measuring}, {"noisy", noisy}, {"faults", faults}, {"lines", lines}, {"slow_usb", slow_usb},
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

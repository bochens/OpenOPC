/* The whole instrument, from the start command to concentrations. */
#include "check.h"
#include "sim_board.h"
#include <math.h>
#include <string.h>

int checks_failed;

static void fresh(uint64_t seed, double per_cm3)
{
    memset(sim.flash, 0xFF, sizeof sim.flash);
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
    for (int i = 0; i < 2; i++) {
        fresh((uint64_t)i, conc[i]);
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
        CHECK(sim_saw("size not calibrated") && !sim_saw("supply voltage low") &&
              !sim_saw("flow off target"), "%s", sim_log);
        CHECK(!sim_saw("too long\"}"), "report did not fit");
        sim_command("stop");
        sim_run(200);
        CHECK(!sim.enable && !sim.pump_on, "still running after stop");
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

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*f)(void); } part[] = {
        {"measuring", measuring}, {"faults", faults}, {"lines", lines},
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

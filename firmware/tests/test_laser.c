/* Laser control on the simulated board: every way to turn it on, and every
 * fault that must turn it off. */
#include "board_api.h"
#include "check.h"
#include "sim_board.h"
#include <math.h>
#include <string.h>

int checks_failed;

/* Rules that must hold in every millisecond of every test. */
static struct {
    float limit;            /* highest current allowed now */
    int over_ms, open_ms;
    bool may_start;         /* a command was given since the last stop */
    bool was_on;
} rule;

static void watch(void)
{
    bool open = !(sim.trap && sim.sw1 && sim.sw2);
    rule.open_ms = open && sim.enable ? rule.open_ms + 1 : 0;
    CHECK(rule.open_ms < 60, "enable stayed high for %d ms with a switch open", rule.open_ms);
    rule.over_ms = sim.current_ma > rule.limit + 5.2f ? rule.over_ms + 1 : 0;
    CHECK(rule.over_ms < 4, "%.1f mA for %d ms, limit %.0f", (double)sim.current_ma,
          rule.over_ms, (double)rule.limit);
    if (sim.enable && !rule.was_on)
        CHECK(rule.may_start, "turned on without a command");
    if (rule.was_on && !sim.enable)
        rule.may_start = false; /* from here on it needs a new command */
    rule.was_on = sim.enable;
}

static void command(const char *t)
{
    if (!strncmp(t, "laser on", 8) || !strncmp(t, "laser focus", 11) ||
        !strncmp(t, "laser test", 10) || !strcmp(t, "start"))
        rule.may_start = true;
    sim_command(t);
}

static void fresh(void)
{
    memset(sim.flash, 0xFF, sizeof sim.flash);
    memset(sim.cover_log, 0xFF, sizeof sim.cover_log);
    memset(&rule, 0, sizeof rule);
    rule.limit = 130;
    sim_reset(1);
    sim.quiet_signal = true;
    sim_run(200);
    sim_lift_cover();
    command("set monitor 2");
}

static bool lit(void) { return sim.current_ma > 5; }

static void on(float ma)
{
    char c[40];
    snprintf(c, sizeof c, "laser on %g", (double)ma);
    sim_clear();
    command(c);
    sim_run(8000);
    CHECK(sim_saw("\"laser on\""), "%s: %s", c, sim_log);
    CHECK_NEAR(sim.current_ma, ma, 1.5);
}

static void expect_off(const char *why, int within_ms)
{
    int i = 0;
    while (!(sim_saw(why) && !sim.enable) && i++ < within_ms)
        sim_run(1);
    CHECK(!sim.enable, "still on after %d ms", within_ms);
    sim_run(20);
    CHECK(sim_saw(why), "expected \"%s\" in: %s", why, sim_log);
    sim_run(3000);
    CHECK(!sim.enable && !lit(), "came back on after: %s", why);
}

static void starting(void)
{
    fresh();
    sim_run(5000);
    CHECK(sim.light_ms == 0, "on at power-up");
    on(130);
    command("laser off");
    CHECK(!sim.enable, "off is not immediate");
    sim_run(2);
    CHECK(!lit(), "still lit");
    on(40);
    on(50); /* one step up without going dark */
    CHECK(!sim_saw("laser off"), "went off while changing the current");
    on(30);
    /* the program restarts: the laser must not */
    sim_reset(2);
    sim_run(3000);
    CHECK(sim.light_ms == 0, "on after a restart");
}

static void cover(void)
{
    /* each switch alone, at each stage of starting */
    static const int when[] = {10, 60, 120, 500, 1500, 3000, 9000};
    for (int s = 0; s < 3; s++)
        for (int k = 0; k < 7; k++) {
            fresh();
            bool *sw = s == 0 ? &sim.trap : s == 1 ? &sim.sw1 : &sim.sw2;
            command("laser on 130");
            sim_run(when[k]);
            *sw = false;
            sim_run(1);
            CHECK(!lit(), "lit with switch %d open", s);
            sim_run(70);
            CHECK(!sim.enable, "enable still high, switch %d, %d ms", s, when[k]);
            *sw = true;
            sim_run(5000);
            CHECK(!lit(), "closing the cover restarted the laser");
        }
    /* A bounce shorter than the tick must stop it too. */
    fresh();
    on(100);
    sim.sw1 = false;
    sim_run(1);
    sim.sw1 = true;
    expect_off("cover opened", 1);
}

static void stuck_switch(void)
{
    /* Switch 2 stays closed when the cover opens. */
    fresh();
    on(100);
    sim.sw1 = false;
    expect_off("cover opened", 1);
    sim_run(1000);
    sim.sw1 = true;
    sim_clear();
    command("laser on 100");
    expect_off("a switch is stuck", 60);
    /* a reset must not forget that, whatever is commanded */
    sim_reset(4);
    sim.quiet_signal = true;
    command("set monitor 2");
    sim.sw1 = false; /* the cover opens again, switch 2 still stuck */
    sim_run(1000);
    sim.sw1 = true;
    static const char *const ways[] = {"laser on 100", "laser focus 60", "laser test 100 resistor"};
    for (int i = 0; i < 3; i++) {
        sim.temp_sensor = i < 2; /* the resistor has none */
        sim_clear();
        command(ways[i]);
        expect_off("a switch is stuck", 60);
    }
    sim.temp_sensor = true;
    CHECK(sim.light_ms == 0, "lit after a reset with a stuck switch");
    /* repaired: the cover opens and closes properly */
    sim.sw1 = sim.sw2 = false;
    sim_run(100);
    sim_clear();
    command("laser on 100");
    expect_off("cover is open", 60);
    sim.sw1 = sim.sw2 = true;
    on(100);
    /* trap missing, cover shut */
    fresh();
    sim.trap = false;
    command("laser on 100");
    expect_off("beam trap missing", 80);
    CHECK(sim.light_ms == 0, "lit without a trap");
}

/* Open the cover while the laser is on, with switch 2 stuck or not. */
static void open_cover(bool stuck)
{
    on(100);
    sim.sw1 = false;
    if (!stuck)
        sim.sw2 = false;
}

/* Power up again with the cover closed, and look if the laser starts. */
static bool starts_after_reset(void)
{
    sim_reset(5);
    sim.quiet_signal = true;
    command("set monitor 2");
    sim_run(200);
    command("laser on 60");
    sim_run(6000);
    return lit();
}

static void remembered(void)
{
    /* nothing stored yet: wants to see the cover open */
    fresh();
    memset(sim.cover_log, 0xFF, sizeof sim.cover_log);
    CHECK(!starts_after_reset(), "started with empty flash");
    sim_lift_cover();
    on(60);

    /* stuck switch, power cut soon after the cover opened */
    fresh();
    open_cover(true);
    sim_run(3);
    CHECK(!starts_after_reset(), "a power cut made it forget the stuck switch");
    CHECK(!starts_after_reset(), "the second power cut did");
    command("defaults");
    command("save");
    CHECK(sim.stores == 1, "not saved");
    CHECK(!starts_after_reset(), "defaults and save made it forget");

    /* power fails while that is written */
    fresh();
    on(100);
    sim.flash_trouble = 2;
    sim.sw1 = false;
    sim_run(2);
    CHECK(!starts_after_reset(), "a half-written record counted as fine");

    /* good switches: one change to store and one back, then no more */
    fresh();
    int before = sim.cover_stores;
    open_cover(false);
    sim_run(1000);
    sim.sw1 = sim.sw2 = true;
    sim_run(1000);
    CHECK(sim.cover_stores == before + 2, "%d writes", sim.cover_stores - before);
    CHECK(starts_after_reset() && sim.cover_stores == 0, "normal power-up");
    command("laser off");
    sim_run(500);
    CHECK(sim.cover_stores == 0, "wrote without a change");

    /* flash broken: must keep refusing, and not write all the time */
    open_cover(true);
    sim.flash_trouble = 1;
    before = sim.cover_stores;
    sim_clear();
    sim_run(100);
    CHECK(sim_saw("could not store"), "%s", sim_log);
    sim.sw2 = false;
    sim_run(4900);
    CHECK(sim.cover_stores - before <= 6, "%d tries in 5 s", sim.cover_stores - before);
    sim.sw1 = sim.sw2 = true;
    sim.flash_trouble = 0;

    /* clearing fails: not proven, so still refused */
    fresh();
    open_cover(true);
    sim_run(100);
    sim.flash_trouble = 1;
    sim.sw2 = false;
    sim_run(100);
    sim.sw1 = sim.sw2 = true;
    command("laser on 100");
    expect_off("a switch is stuck", 60);

    /* past the end of the page */
    fresh();
    for (int i = 0; i < 2 * COVER_RECORDS + 3; i++) {
        board_store_cover_needed(i % 2);
        CHECK(board_cover_needed() == i % 2, "record %d", i);
    }
    CHECK(!sim.lit_store, "wrote flash with the laser on");
}

static void current(void)
{
    fresh();
    sim_clear();
    command("laser on 131");
    CHECK(sim_saw("above the current limit"), "%s", sim_log);
    command("laser on 5");
    command("laser on 100mA");
    command("laser on 0x64g");
    command("laser focus 60mA");
    command("laser test 100,5 resistor");
    command("laser on nan");
    command("laser on");
    sim_run(1000);
    CHECK(sim.light_ms == 0, "refused commands turned it on");

    /* driver gives 60% too much */
    sim.current_error = 1.6f;
    command("laser on 100");
    expect_off("current does not match", 9000);
    CHECK(!lit(), "lit");
    /* monitor reads nothing: must stop at a low current */
    fresh();
    sim.imon_error = 0;
    command("laser on 130");
    float top = 0;
    for (int i = 0; i < 9000; i++) {
        sim_run(1);
        top = fmaxf(top, sim.current_ma);
    }
    CHECK(top < 30, "reached %.0f mA with a dead monitor", (double)top);
    CHECK(sim_saw("does not match"), "%s", sim_log);
    /* monitor reads half: looks like JP1 off, but its voltage says otherwise */
    fresh();
    sim.imon_error = 0.47f;
    command("laser on 70");
    expect_off("can't tell if jumper", 9000);
    /* nothing plugged in */
    fresh();
    sim.diode = false;
    command("laser on 60");
    expect_off("does not match", 9000);
    /* fails while on */
    fresh();
    on(120);
    sim.current_error = 1.2f;
    expect_off("current above the limit", 5);
    fresh();
    on(120);
    sim.current_error = 0.5f;
    expect_off("does not match", 60);
}

static void limits(void)
{
    fresh();
    sim_clear();
    command("laser limit 145");
    CHECK(sim_saw("give the power"), "%s", sim_log);
    command("laser limit 145 95");
    CHECK(sim_saw("more than 90"), "%s", sim_log);
    command("laser limit 160 50");
    CHECK(sim_saw("25 to 150"), "%s", sim_log);
    command("set laser_limit_ma 150");
    CHECK(sim_saw("try: get"), "%s", sim_log);
    static const char *const slips[] = {
        "laser limit 145 0.08", "laser limit 145 39", "laser limit 145 80mA",
        "laser limit 145mA 80", "laser limit 145 80 mW", "laser limit 145 nan", "laser limit inf 80"};
    for (int i = 0; i < 7; i++) {
        sim_clear();
        command(slips[i]);
        CHECK(sim_saw("\"error\"") && !sim_saw("\"ok\""), "%s: %s", slips[i], sim_log);
    }
    sim_clear();
    command("get");
    CHECK(sim_saw("\"laser_limit_ma\":130"), "a refused limit was kept: %s", sim_log);
    command("laser limit 145 80");
    rule.limit = 145;
    on(145);
    sim_clear();
    command("laser limit 150 80");
    CHECK(sim_saw("switch it off first"), "%s", sim_log);
    command("save");
    CHECK(sim.stores == 0, "wrote flash with the laser on");
    command("laser off");
    sim_run(100);
    command("save");
    CHECK(sim.stores == 1, "not stored");
    sim_reset(3);
    sim.quiet_signal = true;
    sim_run(100);
    on(145); /* and an ordinary power-up needs no opening of the cover */
}

static void jumper(void)
{
    fresh();
    sim.jp1 = false;
    on(70);
    CHECK(sim_saw("\"jp1_fitted\":false"), "%s", sim_log);
    command("laser off");
    sim_run(100);
    sim_clear();
    command("laser on 100");
    expect_off("jumper JP1 is off", 9000);

    /* focus: only with JP1 off, at most 71 mA, 30 s at most */
    sim_clear();
    command("laser focus 72");
    CHECK(sim_saw("71 mA at most"), "%s", sim_log);
    sim.light_ms = 0;
    command("laser focus 40");
    sim_run(3000);
    CHECK_NEAR(sim.current_ma, 40, 1);
    for (int ma = 41; ma <= 71; ma++) {
        char c[20];
        snprintf(c, sizeof c, "laser focus %d", ma);
        command(c);
        sim_run(600);
        CHECK_NEAR(sim.current_ma, fminf((float)ma, 70.75f), 1.2);
    }
    expect_off("time limit", 30000);
    CHECK(sim.light_ms <= 30000, "lit for %d ms", sim.light_ms);
    sim.jp1 = true;
    command("laser focus 50");
    expect_off("remove jumper", 9000);
}

static void temperature(void)
{
    static const float bad[] = {-3, 62};
    for (int i = 0; i < 2; i++) {
        fresh();
        on(100);
        sim.laser_c = bad[i];
        expect_off("temperature out of range", 3);
        sim_clear();
        command("laser on 100");
        expect_off("temperature out of range", 60);
    }
    fresh();
    on(100);
    sim.temp_sensor = false;
    expect_off("sensor open or shorted", 3);
}

static void resistor(void)
{
    fresh();
    rule.limit = 150;
    sim_clear();
    command("laser test 150");
    CHECK(sim_saw("unplug the laser"), "%s", sim_log);
    command("laser test 150 resistor");
    expect_off("may be the real laser", 60);
    CHECK(sim.light_ms == 0, "test mode lit the real laser");
    sim.temp_sensor = false;
    sim.samples_stop = true; /* needs no detector */
    command("laser test 150 resistor");
    sim_run(9000);
    CHECK_NEAR(sim.current_ma, 150, 1.5);
    sim.temp_sensor = true; /* someone plugs the laser in */
    expect_off("may be the real laser", 3);
    sim.temp_sensor = false;
    sim_clear();
    command("laser test 100 resistor");
    sim_run(599000);
    CHECK(lit(), "test ended early");
    expect_off("time limit", 2000);
}

static void stray(void)
{
    fresh();
    on(120);
    sim_run(5000);
    for (int i = 0; i < 60000; i++) { /* slow drift by 60% in a minute is fine */
        sim.signal.stray_na = 200 + 120 * i / 60000.0;
        sim_run(1);
    }
    CHECK(lit(), "slow drift stopped it: %s", sim_log);
    sim.signal.stray_na = 600;
    expect_off("stray light", 400);
    fresh();
    on(120);
    sim_run(5000);
    sim.signal.stray_na = 60; /* a drop counts as well */
    expect_off("stray light", 400);
    /* far too much from the start */
    fresh();
    sim.signal.stray_na = 6000;
    command("laser on 130");
    expect_off("stray light", 9000);
    /* detector samples stop */
    fresh();
    on(120);
    sim.samples_stop = true;
    expect_off("no samples", 150);
    /* drift from the stored value is reported, not acted on */
    fresh();
    on(120);
    sim_run(3000);
    command("laser stray store");
    command("laser off");
    sim_run(100);
    sim.signal.stray_na = 400;
    on(120);
    sim_run(3000);
    sim_clear();
    command("status");
    CHECK(sim_saw("\"stray_drifted\":true"), "%s", sim_log);
}

/* Commissioning as the README says, up to the usual and the highest limit */
static void trap_steps(void)
{
    static const int ma[] = {71, 80, 90, 100, 110, 120, 130, 140, 150};
    fresh();
    command("set monitor 1");
    command("set hold_light 0");
    command("laser limit 150 85");
    rule.limit = 150;
    for (int i = 0; i < 9; i++) {
        on((float)ma[i]);
        sim_clear();
        command("laser monitor store");
        CHECK(sim_saw("\"ok\""), "%d mA: %s", ma[i], sim_log);
    }
    command("laser off");
    sim_run(100);
    command("set hold_light 1");
    command("set laser_ma 120");
    command("save");
    sim_reset(6); /* all points survive a power-up */
    sim.quiet_signal = true;
    sim_run(100);
    on(150);
    sim.trap_reflection = 0.4f;
    expect_off("beam trap signal", 30);
}

/* Store the trap signal from 71 mA up to top, with the laser as designed. */
static void store_up_to(int top)
{
    fresh();
    command("set monitor 1");
    for (int ma = 71; ma <= top; ma = ma == 71 ? 80 : ma + 10) {
        on((float)ma);
        command("laser monitor store");
    }
    command("laser off");
    sim_run(500);
}

static float light(void) { return sim.efficiency * (sim.current_ma - 60) / 70; }

/* Run and return the highest current seen */
static float top_current(int ms)
{
    float top = 0;
    while (ms--) {
        sim_run(1);
        top = fmaxf(top, sim.current_ma);
    }
    return top;
}

static void hold(void)
{
    /* the laser warms up and gets 10% weaker, then 10% stronger than at first */
    store_up_to(130);
    on(120);
    float want = 60.0f / 70, low = 9, high = 0;
    for (int i = 0; i < 600; i++) {
        sim.efficiency = i < 300 ? 1 - 0.1f * (float)i / 300 : 0.9f + 0.2f * (float)(i - 300) / 300;
        sim_run(1000);
        low = fminf(low, light() / want);
        high = fmaxf(high, light() / want);
    }
    printf("light while the laser changes by 20%%: %.3f to %.3f of the stored value\n",
           (double)low, (double)high);
    CHECK(low > 0.985f && high < 1.015f, "%.3f to %.3f", (double)low, (double)high);
    sim_run(60000);
    CHECK_NEAR(light() / want, 1, 0.003);
    sim_clear();
    command("status");
    CHECK(sim_saw("\"light_hold\":\"steady\"") && sim_value("laser_trim_ma") < -4, "%s", sim_log);
    command("laser monitor store"); /* would store a trimmed current */
    CHECK(sim_saw("laser monitor clear"), "%s", sim_log);

    /* a store while the laser is on: the average must not start from an old value */
    for (int again = 0; again < 2; again++) {
        fresh();
        command("set monitor 1");
        if (again) {
            store_up_to(130);
            on(130);
            command("laser off");
            sim_run(500);
            command("laser monitor clear");
        }
        on(71);
        command("laser monitor store");
        for (int i = 0; i < 30; i++) {
            sim_run(100);
            sim_clear();
            command("status");
            CHECK(fabs(sim_value("light") - 1) < 0.02 && !sim_saw("odd"),
                  "light %.3f after a store, run %d", sim_value("light"), again);
            CHECK(fabsf(sim.current_ma - 71) < 0.3f, "trimmed to %.2f", (double)sim.current_ma);
        }
    }

    /* no room above the limit */
    store_up_to(130);
    on(130);
    sim.efficiency = 0.9f;
    CHECK(top_current(120000) < 130.3f, "went above the limit");
    sim_clear();
    command("status");
    CHECK(sim_saw("at its limit") && lit(), "%s", sim_log);
    command("laser off");
    sim_run(500);
    sim.efficiency = 1;
    on(130); /* and it starts from the asked current again */
    CHECK(sim.current_ma < 130.3f, "%.1f mA", (double)sim.current_ma);

    /* never above the highest current that was stored */
    store_up_to(100);
    on(100);
    sim.efficiency = 0.85f;
    CHECK(top_current(120000) < 100.3f, "rose above the highest stored current");

    /* JP1 off: 70 mA stays the most */
    store_up_to(80);
    sim.jp1 = false;
    on(70); /* below the first stored point: nothing to hold to */
    sim.efficiency = 0.7f;
    CHECK(top_current(60000) < 70.5f, "rose without a stored signal");

    /* switched off by the setting */
    store_up_to(120);
    command("set hold_light 0");
    on(110);
    sim.efficiency = 0.9f;
    CHECK(top_current(60000) < 110.3f, "trimmed although switched off");
}

/* The light is right and the reading is wrong */
static void hold_misled(void)
{
    /* dust or a loose photodiode, up to where the trap check acts */
    static const float reads[] = {0.95f, 0.88f, 0.82f, 0.78f, 0.7f, 0.6f, 0.55f, 1.3f, 1.8f};
    for (int i = 0; i < 9; i++) {
        store_up_to(130);
        on(100);
        sim.trap_reflection = reads[i];
        float top = top_current(120000);
        CHECK(lit() && top < 110.3f, "reading %g: %.1f mA", (double)reads[i], (double)top);
        if (reads[i] < 0.8f || reads[i] > 1.25f)
            CHECK(top < 100.3f, "believed a reading of %g: %.1f mA", (double)reads[i], (double)top);
    }
    /* a trim that was right is taken back when the reading becomes odd */
    store_up_to(130);
    on(100);
    sim.efficiency = 0.9f;
    sim_run(60000);
    CHECK(sim.current_ma > 103, "not trimmed: %.1f", (double)sim.current_ma);
    sim.trap_reflection = 0.7f;
    sim_clear();
    sim_run(60000);
    CHECK(sim.current_ma < 100.3f, "kept a trim it can't trust: %.1f", (double)sim.current_ma);
    command("status");
    CHECK(sim_saw("reading is odd"), "%s", sim_log);
    /* unplugged, or at the top: the trap check switches off, without a rise */
    for (int i = 0; i < 2; i++) {
        store_up_to(130);
        on(100);
        sim_clear();
        sim.trap_reflection = i ? 50 : 0;
        CHECK(top_current(30) < 100.3f, "rose");
        expect_off("beam trap signal", 1);
    }
    /* slowly dirty glass: rises by 10 mA at most, then is taken back */
    store_up_to(130);
    on(100);
    float top = 0;
    for (int i = 0; i < 400; i++) {
        sim.trap_reflection = 1 - 0.4f * (float)i / 400;
        top = fmaxf(top, top_current(1000));
    }
    sim_run(30000); /* it is taken back at 0.2 mA/s */
    CHECK(top < 110.3f && sim.current_ma < 100.3f, "top %.1f, end %.1f", (double)top,
          (double)sim.current_ma);
}

static void trap_monitor(void)
{
    fresh();
    command("set monitor 0");
    sim_clear();
    command("laser on 100");
    CHECK(sim_saw("trap photodiode"), "%s", sim_log);
    sim_run(1000);
    CHECK(sim.light_ms == 0, "started undecided above 71 mA");
    command("set monitor 1");
    sim_clear();
    command("laser on 72");
    CHECK(sim_saw("laser monitor store"), "%s", sim_log);
    static const int ma[] = {71, 81, 91, 101};
    for (int i = 0; i < 4; i++) {
        on((float)ma[i]);
        sim_run(500);
        sim_clear();
        command("laser monitor store");
        CHECK(sim_saw("\"ok\""), "%d mA: %s", ma[i], sim_log);
    }
    sim_clear();
    command("laser on 125");
    CHECK(sim_saw("laser monitor store"), "%s", sim_log);
    on(110);
    /* the checks can't be switched off, or the current raised, while it is on */
    static const char *const no[] = {"set monitor 2", "set monitor 0", "set laser_ma 60"};
    for (int i = 0; i < 3; i++) {
        sim_clear();
        command(no[i]);
        CHECK(sim_saw("switch it off first"), "%s: %s", no[i], sim_log);
    }
    sim.trap_reflection = 0.7f;
    sim_run(2000);
    CHECK(lit(), "30%% less is still normal");
    sim.trap_reflection = 0.4f;
    expect_off("beam trap signal", 30);
    sim.trap_reflection = 2.3f;
    sim_clear();
    command("laser on 110");
    expect_off("beam trap signal", 9000);
    /* laser turned in its holder: far too much light on the photodiode */
    sim.trap_reflection = 1;
    on(110);
    sim.trap_reflection = 50;
    expect_off("beam trap signal", 30);
    /* and that can't be stored as normal */
    command("laser monitor clear");
    on(71);
    sim_clear();
    command("laser monitor store");
    CHECK(sim_saw("too strong"), "%s", sim_log);
    command("laser off");
    sim_run(100);
    sim.trap_reflection = 1;
    for (int i = 0; i < 4; i++) {
        on((float)ma[i]);
        sim_run(500);
        command("laser monitor store");
    }
    /* glass gone before the start: stop before full current */
    command("laser off");
    sim_run(3000);
    sim.trap_reflection = 0;
    sim_clear();
    command("laser on 110");
    float top = 0;
    for (int i = 0; i < 9000; i++) {
        sim_run(1);
        top = fmaxf(top, sim.current_ma);
    }
    CHECK(top < 80, "reached %.0f mA without trap glass", (double)top);
    CHECK(!lit(), "stayed on");
    /* the camera takes the mirror's place while focusing */
    sim.jp1 = false;
    command("laser focus 71");
    sim_run(9000);
    CHECK(lit(), "focus must skip the trap check: %s", sim_log);
}

/* Random switches, faults and commands. Only the rules in watch() count. */
static void random_events(uint64_t seed)
{
    static const char *const words[] = {
        "laser on 130", "laser on 60", "laser on 71", "laser off", "laser focus 60",
        "laser test 150 resistor", "start", "stop", "status", "laser limit 100",
        "laser limit 130", "pump on", "pump off", "laser stray store", "set monitor 1",
        "set monitor 2", "laser monitor store", "pulses list", "save", "get", "burst",
        "laser", "laser on 1e9", "laser on -5", "set laser_ma 80", "laser on 70 70 70",
        "laser on 100", "laser monitor clear"};
    signal_t r;
    int starts = 0;
    fresh();
    signal_init(&r, seed);
    for (int i = 0; i < 5000; i++) {
        if (signal_random(&r) < 0.12)
            sim.trap = signal_random(&r) < 0.97;
        if (signal_random(&r) < 0.15) /* the cover moves both switches */
            sim.sw1 = sim.sw2 = signal_random(&r) < 0.7;
        if (signal_random(&r) < 0.02) /* one switch fails for a while */
            sim.sw1 = !sim.sw1;
        if (signal_random(&r) < 0.01)
            sim.jp1 = signal_random(&r) < 0.5;
        if (signal_random(&r) < 0.02)
            sim.temp_sensor = signal_random(&r) < 0.85;
        if (signal_random(&r) < 0.02)
            sim.current_error = signal_random(&r) < 0.8 ? 1 : (float)(2 * signal_random(&r));
        if (signal_random(&r) < 0.02)
            sim.usb = signal_random(&r) < 0.8;
        if (signal_random(&r) < 0.3) {
            /* the limit for test mode is higher */
            const char *c = words[(int)(signal_random(&r) * 28)];
            rule.limit = 150;
            command(c);
        }
        bool was = lit();
        sim_run((int)(signal_random(&r) * signal_random(&r) * 1500) + 1);
        starts += !was && lit();
    }
    printf("random events: %.1f simulated hours, laser started %d times\n",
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
        {"starting", starting}, {"cover", cover}, {"stuck_switch", stuck_switch}, {"remembered", remembered},
        {"current", current}, {"limits", limits}, {"jumper", jumper},
        {"temperature", temperature}, {"resistor", resistor}, {"stray", stray},
        {"trap_monitor", trap_monitor}, {"trap_steps", trap_steps}, {"hold", hold}, {"hold_misled", hold_misled}, {"random1", random1},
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

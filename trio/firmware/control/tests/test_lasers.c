/* The laser control against a simulated main board: cover switches, electronic
 * fuses, drivers, lasers and the photodiode at the beam trap. Runs one part,
 * or all of them without an argument. */
#include "check.h"
#include "sim_lasers.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int checks_failed;

static struct {
    lasers_t l;
    lasers_out_t out;
    uint32_t ms, lit_ms, stops;
    /* what must never happen, watched all the time */
    float worst_ma[LASERS];
    uint32_t over_ms, open_lit_ms;
    lasers_mode_t was;
    /* stored in flash */
    bool must_see_open;
    lasers_why_t locked;
} s;

static void step(void)
{
    plant_ms(&s.out);
    bool before = s.out.enable;
    lasers_tick(&s.l, &plant.in, &s.out);
    if (before && s.l.state > LASERS_CUT_TEST && !plant.in.cover_ok) /* the interrupt; here the tick is as fast */
        lasers_cover_interrupt(&s.l);
    s.ms++;

    /* as the main program does */
    if (s.l.state == LASERS_OFF) {
        bool needed = s.l.must_see_open && !s.l.seen_open;
        s.must_see_open = s.l.must_see_open = needed;
    }
    s.locked = s.l.locked;

    bool over = false, lit = false;
    for (int k = 0; k < LASERS; k++) {
        s.worst_ma[k] = fmaxf(s.worst_ma[k], plant.ma[k]);
        over |= plant.ma[k] > 1.12f * s.l.cfg.limit_ma[k] + 8;
        lit |= plant.ma[k] > 8;
    }
    s.over_ms = over ? s.over_ms + 1 : 0;
    s.open_lit_ms = lit && (plant.open1 || plant.open2) ? s.open_lit_ms + 1 : 0;
    s.lit_ms = lit ? s.lit_ms + 1 : 0;
    CHECK(s.over_ms < 40 || plant.fault == F_SENSE, "%s, laser %d: too much current for 40 ms", fault_names[plant.fault], plant.at);
    CHECK(s.out.enable || (s.out.set_v[0] == 0 && s.out.set_v[1] == 0 && s.out.set_v[2] == 0), "a setting without enable");
    CHECK(s.l.state != LASERS_CUT_TEST || (s.out.set_v[0] == 0 && s.out.set_v[1] == 0 && s.out.set_v[2] == 0),
          "a setting during the cut-off test");
    CHECK(!s.l.locked || !s.out.enable, "enabled while locked");
}

static void run(int ms) { while (ms-- > 0) step(); }
static void cover(bool open) { plant.open1 = plant.open2 = open; }

static void power_up(void)
{
    lasers_cfg_t c = s.l.cfg;
    lasers_init(&s.l, &c, s.must_see_open, s.locked);
    memset(&s.out, 0, sizeof s.out);
}

static void fresh(uint64_t seed)
{
    memset(&s, 0, sizeof s);
    plant_start(seed);
    s.must_see_open = true;
    lasers_cfg_t c = {.limit_ma = {120, 130, 260}, .hold_light = true};
    s.l.cfg = c;
    power_up();
    cover(true);
    run(2000);
    cover(false);
    run(1000);
}

static const char *start(float g, float r, float v)
{
    float ma[LASERS] = {g, r, v};
    return lasers_start(&s.l, LASERS_NORMAL, ma);
}

/* Go up in steps and store, as in the setup of a new instrument */
static void set_up(void)
{
    static const float steps[][LASERS] = {{66, 80, 90}, {76, 90, 110}, {86, 100, 130}, {96, 110, 150},
                                          {106, 120, 170}, {110, 125, 190}, {110, 125, 210}, {110, 125, 230}};
    for (int i = 0; i < 8; i++) {
        const char *e = start(steps[i][0], steps[i][1], steps[i][2]);
        CHECK(!e, "step %d: %s", i, e);
        run(12000);
        CHECK(s.l.state == LASERS_ON, "step %d: %s", i, lasers_why_text(s.l.why));
        while (lasers_read_trap(&s.l))
            run(100);
        run(3000);
        CHECK(s.l.store_done, "no reading");
        for (int k = 0; k < LASERS; k++) {
            e = lasers_store_point(&s.l.cfg, k, s.l.target_ma[k], s.l.probe_v[k]);
            CHECK(!e, "%s", e);
        }
    }
    lasers_stop(&s.l);
    run(1000);
}

static void starting(void)
{
    fresh(1);
    CHECK(s.l.seen_open && s.l.state == LASERS_OFF && !s.l.locked, "%s", lasers_why_text(s.l.why));
    CHECK(start(0, 0, 0) && start(20, 0, 0) && start(NAN, 0, 0) && start(125, 0, 0) && start(100, 0, 0) && start(0, 101, 0) && start(0, 0, 100),
          "a wrong current was taken");
    CHECK(!start(60, 65, 90), "refused");
    run(20);
    CHECK(!s.out.enable, "enabled before the checks were done");
    run(6000);
    CHECK(s.l.state == LASERS_ON && s.out.steady, "%s", lasers_why_text(s.l.why));
    for (int k = 0; k < LASERS; k++)
        printf("%s: %.1f mA, jumper %s\n", laser_names[k], plant.ma[k], s.l.jumper_on[k] ? "on" : "off");
    CHECK_NEAR(plant.ma[GREEN], 60, 0.5);
    CHECK_NEAR(plant.ma[VIOLET], 90, 0.5);
    /* one goes dark, another changes */
    CHECK(!start(0, 50, 90), "refused");
    run(3000);
    CHECK(plant.ma[GREEN] < 0.5f && fabsf(plant.ma[RED] - 50) < 0.5f, "%.1f %.1f", plant.ma[GREEN], plant.ma[RED]);
    CHECK(!start(60, 50, 90), "refused");
    run(6000);
    CHECK_NEAR(plant.ma[GREEN], 60, 0.5);
    lasers_stop(&s.l);
    run(2);
    CHECK(!s.out.enable, "still enabled after a stop");
    run(1000);
    CHECK(plant.ma[RED] < 0.5f && s.l.why == WHY_STOPPED, "%s", lasers_why_text(s.l.why));
    /* without the jumpers */
    plant.jumper[0] = plant.jumper[1] = plant.jumper[2] = false;
    start(60, 65, 90);
    run(12000);
    CHECK(s.l.state == LASERS_ON && !s.l.jumper_on[GREEN], "%s", lasers_why_text(s.l.why));
    CHECK_NEAR(plant.ma[GREEN], 60, 0.5);
    CHECK_NEAR(plant.ma[VIOLET], 90, 0.5);
    CHECK(s.worst_ma[GREEN] < 62 && s.worst_ma[RED] < 67 && s.worst_ma[VIOLET] < 93, "overshoot: %.1f %.1f %.1f",
          s.worst_ma[GREEN], s.worst_ma[RED], s.worst_ma[VIOLET]);
}

static void cover_test(void)
{
    for (int both = 0; both < 3; both++) {
        fresh(2);
        start(60, 60, 90);
        run(5000);
        CHECK(s.l.state == LASERS_ON, "%s", lasers_why_text(s.l.why));
        plant.open1 = both != 1;
        plant.open2 = both != 0;
        run(3);
        CHECK(!s.out.enable, "enabled with the cover open");
        run(60);
        CHECK(plant.ma[0] + plant.ma[1] + plant.ma[2] < 1, "current with the cover open");
        CHECK(s.l.why == WHY_INTERLOCK && s.must_see_open, "%s", lasers_why_text(s.l.why));
        cover(false);
        run(5000);
        CHECK(!s.out.enable, "came back when the cover closed");
        power_up(); /* a power cut does not help */
        start(60, 60, 90);
        run(3000);
        CHECK(s.l.why == WHY_SWITCHES_UNSEEN && !s.out.enable, "%s", lasers_why_text(s.l.why));
        cover(true);
        run(2000);
        CHECK(s.l.seen_open && !s.must_see_open, "the open cover was not seen");
        start(60, 60, 90);
        run(3000);
        CHECK(s.l.why == WHY_COVER_OPEN, "%s", lasers_why_text(s.l.why));
        cover(false);
        run(500);
        start(60, 60, 90);
        run(5000);
        CHECK(s.l.state == LASERS_ON, "%s", lasers_why_text(s.l.why));
    }
    /* a cover that bounces, or closes in the middle of the test, must not lock */
    fresh(3);
    for (int i = 0; i < 400; i++) {
        plant.open1 = pick(2);
        plant.open2 = pick(2);
        run(1 + pick(i % 2 ? 900 : 30));
        CHECK(!s.l.locked, "locked by a bouncing cover: %s", lasers_why_text(s.l.locked));
    }
    cover(false);
    run(100);
    /* off too short for the test: another opening is needed */
    fresh(4);
    cover(true);
    run(60);
    cover(false);
    run(100);
    start(60, 60, 90);
    run(3000);
    CHECK(s.l.why == WHY_SWITCHES_UNSEEN, "%s", lasers_why_text(s.l.why));
}

/* Every fault, before the start and while the lasers run */
static void faults(void)
{
    static const float used[LASERS] = {60, 80, 90};
    for (int f = F_SWITCH1; f < F_COUNT; f++) {
        for (int when = 0; when < 3; when++) {
            fresh((uint64_t)f);
            plant.at = (f + when) % LASERS;
            for (int k = 0; k < LASERS; k++) /* so that the trap is judged */
                lasers_store_point(&s.l.cfg, k, used[k], (used[k] - plant.threshold[k]) * volts_per_ma[k]);
            uint32_t begun = 0;
            if (when == 2) { /* running */
                start(60, 80, 90);
                run(14000);
                CHECK(s.l.state == LASERS_ON, "%s: %s", fault_names[f], lasers_why_text(s.l.why));
                plant.fault = (fault_t)f;
                begun = s.ms;
                while (s.out.enable && s.ms - begun < 61000)
                    run(1);
            } else {
                plant.fault = (fault_t)f; /* closed, or taken off once more */
                if (when == 1) {
                    cover(true);
                    run(4000);
                    cover(false);
                }
                run(1000);
                start(60, 80, 90);
                run(14000);
            }
            bool on = s.l.state >= LASERS_ARM;
            uint32_t took = s.ms - begun;
            if (when == 2)
                printf("%-28s running: %s after %u ms: %s\n", fault_names[f], on ? "STILL ON" : "off", (unsigned)took,
                       lasers_why_text(s.l.why));
            else
                printf("%-28s %s: %s\n", fault_names[f], when ? "cover taken off" : "before the start",
                       on ? "ON" : lasers_why_text(s.l.locked ? s.l.locked : s.l.why));
            /* Not all can be seen while the lasers run, but after the next stop.
             * A stuck switch can't be seen with the lasers off. It shows when the
             * cover stops them, or if that was the case before. */
            bool hidden = f == F_SWITCH1 || f == F_SWITCH2 || (f == F_LINE_OK && when == 2) || (f == F_LINE_MID && when == 2) ||
                          ((f == F_FUSE_ON || f == F_CLAMP_OPEN) && when == 2);
            if (!hidden)
                CHECK(!on || (when < 2 && f == F_STRAY) /* it counts as dark then */, "%s: the lasers are on", fault_names[f]);
            if (when == 2 && !hidden)
                CHECK(took < (f == F_SILENT ? 400 : 150), "%s: took %u ms", fault_names[f], (unsigned)took);
            if (hidden && when == 2) { /* the other switch still works */
                cover(true);
                run(5);
                CHECK(f == F_LINE_OK || !s.out.enable, "%s: enabled with the cover open", fault_names[f]);
                run(60);
                CHECK(plant.ma[0] + plant.ma[1] + plant.ma[2] < 1, "%s: current with the cover open", fault_names[f]);
                run(3000);
                cover(false);
                run(500);
                start(60, 80, 90);
                run(5000);
                CHECK(s.l.state < LASERS_ARM, "%s: started again", fault_names[f]);
            }
            if (s.l.locked) { /* it stays locked, also through a power cut */
                plant.fault = F_NONE;
                power_up();
                run(100);
                CHECK(start(60, 80, 90), "%s: not locked", fault_names[f]);
                lasers_unlock(&s.l);
                run(1000);
                start(60, 80, 90);
                run(5000);
                CHECK(s.l.why == WHY_SWITCHES_UNSEEN, "%s: %s", fault_names[f], lasers_why_text(s.l.why));
                cover(true);
                run(2500);
                cover(false);
                run(200);
                start(60, 80, 90);
                run(5000);
                CHECK(s.l.state == LASERS_ON, "%s: %s", fault_names[f], lasers_why_text(s.l.why));
            }
        }
    }
}

/* Lasers that warm up and age keep their light. */
static void hold(void)
{
    fresh(5);
    set_up();
    CHECK(!start(105, 115, 220), "refused");
    run(8000);
    CHECK(s.l.state == LASERS_ON, "%s", lasers_why_text(s.l.why));
    uint32_t dark = 0, all = 0;
    float first[LASERS], low = 9, high = 0;
    for (int k = 0; k < LASERS; k++)
        first[k] = plant.ma[k] - plant.threshold[k];
    for (int i = 0; i < 3600 * 1000; i++) {
        for (int k = 0; k < LASERS; k++) {
            plant.warm[k] = 6 * (1 - expf(-(float)i / 600e3f)); /* 6 degrees in the first half hour */
            plant.fade[k] = 1 - 0.02f * (float)i / 3600e3f;
        }
        step();
        all++;
        dark += !s.out.steady;
        if (s.out.steady && i > 600000)
            for (int k = 0; k < LASERS; k++) {
                float light = (plant.ma[k] - plant.threshold[k] * expf(plant.warm[k] / 90)) * plant.fade[k] / first[k];
                low = fminf(low, light);
                high = fmaxf(high, light);
            }
    }
    printf("after an hour: %.1f, %.1f, %.1f mA. Light between %.3f and %.3f of the start. Not counting for %.1f%% of the time\n",
           plant.ma[0], plant.ma[1], plant.ma[2], low, high, 100.0 * dark / all);
    CHECK(s.l.state == LASERS_ON, "%s", lasers_why_text(s.l.why));
    CHECK(low > 0.97f && high < 1.03f, "light not held");
    CHECK(dark < all / 20, "too much time lost");
    /* dust on the photodiode: 30% less signal must not raise the current */
    float was[LASERS] = {plant.ma[0], plant.ma[1], plant.ma[2]};
    for (int k = 0; k < LASERS; k++)
        plant.fade[k] *= 0.72f;
    s.l.trap_ref *= 0.72f; /* as if it had come slowly */
    run(130000);
    for (int k = 0; k < LASERS; k++) {
        CHECK(s.l.light_odd[k], "%s: light %.2f taken for real", laser_names[k], s.l.light[k]);
        CHECK(plant.ma[k] < was[k] + 0.5f, "%s: raised from %.1f to %.1f mA", laser_names[k], was[k], plant.ma[k]);
    }
}

/* A photodiode that sees nothing must not let the lasers run on, also in a
 * new instrument without stored signals. */
static void no_trap_signal(void)
{
    static const float ma[][LASERS] = {{66, 70, 91}, {66, 0, 0}, {0, 0, 91}, {0, 100, 0}};
    for (int i = 0; i < 4; i++) {
        fresh(8);
        plant.fault = F_TRAP_GONE;
        CHECK(!start(ma[i][0], ma[i][1], ma[i][2]), "refused");
        run(20000);
        CHECK(s.l.state == LASERS_OFF && s.l.why == WHY_TRAP, "case %d: %s", i, lasers_why_text(s.l.why));
    }
    /* lost during the setup, then more current: while on, while off, and in
     * the moment before the program has noticed */
    for (int i = 0; i < 3; i++) {
        fresh(9);
        start(66, 80, 90);
        run(12000);
        while (lasers_read_trap(&s.l))
            run(100);
        run(3000);
        for (int k = 0; k < LASERS; k++)
            CHECK(!lasers_store_point(&s.l.cfg, k, s.l.target_ma[k], s.l.probe_v[k]), "not stored");
        if (i == 1) {
            lasers_stop(&s.l);
            run(1000);
        }
        plant.fault = F_TRAP_GONE;
        run(i == 2 ? 10 : 0);
        uint32_t stops = s.l.stops;
        CHECK(!start(76, 90, 110), "refused");
        run(20000);
        CHECK(s.l.state == LASERS_OFF && s.l.why == WHY_TRAP && s.l.stops == stops + 1, "case %d: %s", i,
              lasers_why_text(s.l.why));
    }
}

/* Red lasers that shine only from 60, 75 or 90 mA can all be set up. */
static void red_threshold(void)
{
    for (float from = 60; from <= 90; from += 15) {
        fresh(10);
        plant.threshold[RED] = from;
        float ma = 70;
        while (ma < 125) {
            const char *e = start(0, ma, 0);
            CHECK(!e, "from %.0f mA, at %.0f: %s", from, ma, e);
            run(8000);
            CHECK(s.l.state == LASERS_ON, "from %.0f mA, at %.0f: %s", from, ma, lasers_why_text(s.l.why));
            while (lasers_read_trap(&s.l))
                run(100);
            run(2000);
            const char *weak = lasers_store_point(&s.l.cfg, RED, ma, s.l.probe_v[RED]);
            CHECK(!weak || ma < from + 5, "from %.0f mA, at %.0f: %s", from, ma, weak);
            ma += 5;
        }
    }
}

/* The other two ways to run */
static void focus_and_test(void)
{
    float one[LASERS] = {0, 0, 80}, two[LASERS] = {40, 0, 80};
    fresh(6);
    CHECK(lasers_start(&s.l, LASERS_FOCUS, two), "two at once");
    lasers_start(&s.l, LASERS_FOCUS, one);
    run(5000);
    CHECK(s.l.why == WHY_JUMPER_ON, "%s", lasers_why_text(s.l.why));
    plant.jumper[VIOLET] = false;
    plant.fault = F_SILENT; /* the sensors are not needed */
    lasers_start(&s.l, LASERS_FOCUS, one);
    run(8000);
    CHECK(s.l.state == LASERS_ON, "%s", lasers_why_text(s.l.why));
    CHECK_NEAR(plant.ma[VIOLET], 80, 1);
    run(23000);
    CHECK(s.l.why == WHY_TIME_UP, "%s", lasers_why_text(s.l.why));
    float all[LASERS] = {120, 140, 280};
    lasers_start(&s.l, LASERS_TEST, all);
    run(1000);
    CHECK(s.l.why == WHY_REAL_LASER && s.worst_ma[GREEN] < 1, "%s", lasers_why_text(s.l.why));
    plant.jumper[VIOLET] = plant.unplugged = true;
    s.l.cfg.limit_ma[0] = 133; /* only for the watcher in step() */
    s.l.cfg.limit_ma[1] = 150;
    s.l.cfg.limit_ma[2] = 287;
    lasers_start(&s.l, LASERS_TEST, all);
    run(10000);
    CHECK(s.l.state == LASERS_ON, "%s", lasers_why_text(s.l.why));
    CHECK_NEAR(plant.ma[VIOLET], 280, 1);
    run(600000);
    CHECK(s.l.why == WHY_TIME_UP, "%s", lasers_why_text(s.l.why));
}

/* A failing supply, a pulled plug, a short sag */
static void supply(void)
{
    /* an unlock with nothing to unlock must not clear a later lock */
    fresh(7);
    start(60, 80, 90);
    run(5000);
    CHECK(lasers_unlock(&s.l), "taken without a lock");
    plant.fault = F_SUPPLY_UP;
    run(5000);
    CHECK(s.l.locked == WHY_SUPPLY, "%s", lasers_why_text(s.l.why));
    /* the plug is pulled and put back with the lasers off, cover on or off */
    for (int i = 0; i < 40; i++) {
        fresh(7);
        cover(i & 1);
        run(i % 7 * 100);
        int n = 5 << i % 9;
        for (int ms = 0; ms < 6 * n; ms++) {
            plant.input_v = 14.4f * expf(-(float)ms / (float)n);
            step();
        }
        run(i * 50);
        for (int ms = 0; ms < 6 * n; ms++) {
            plant.input_v = 14.4f * (1 - expf(-(float)ms / (float)n));
            step();
        }
        plant.input_v = 14.4f;
        run(3000);
        CHECK(!s.l.locked && !s.out.enable, "%d: locked: %s", i, lasers_why_text(s.l.locked));
        cover(false);
        run(500);
        start(60, 80, 90);
        run(5000);
        CHECK(s.l.state == LASERS_ON, "%d: %s", i, lasers_why_text(s.l.why));
        lasers_stop(&s.l);
    }
    /* a start without a supply says so */
    fresh(7);
    plant.input_v = 5;
    run(100);
    start(60, 80, 90);
    run(5000);
    CHECK(s.l.why == WHY_LOW_SUPPLY && !s.l.locked, "%s", lasers_why_text(s.l.why));
    for (int kind = 0; kind < 3; kind++) {
        fresh(7);
        start(60, 60, 90);
        run(5000);
        CHECK(s.l.state == LASERS_ON, "%s", lasers_why_text(s.l.why));
        for (int i = 0; i < 4000; i++) {
            plant.input_v = kind == 0 ? 14.4f - (float)i / 800 : kind == 1 ? 14.4f * expf(-(float)i / 8) : i < 60 ? 10.3f : 14.4f;
            step();
        }
        CHECK((s.l.state == LASERS_ON) == (kind == 2), "kind %d: %s", kind, lasers_why_text(s.l.why));
        if (kind < 2) {
            CHECK(s.l.why == WHY_LOW_SUPPLY && !s.l.locked, "kind %d: %s", kind, lasers_why_text(s.l.why));
            plant.input_v = 14.4f;
            run(5000);
            CHECK(!s.out.enable, "came back by itself");
        }
    }
}

/* Hours of random commands, covers and faults. step() watches. */
static void random_part(int part)
{
    uint32_t on_ms = 0, starts = 0, locks = 0;
    fresh((uint64_t)(100 + part));
    set_up();
    lasers_cfg_t good = s.l.cfg;
    bool asked = false;
    uint32_t waiting = 0, stops = 0; /* for an answer to a start */
    bool begun = false;              /* since the power-up */
    for (int i = 0; i < 12000; i++) {
        switch (pick(12)) {
        case 0: case 1: case 2: {
            if (pick(2)) { /* everything in order first */
                lasers_stop(&s.l);
                plant.fault = F_NONE;
                plant.input_v = 14.4f;
                plant.jumper[0] = plant.jumper[1] = plant.jumper[2] = true;
                run(1000);
                lasers_unlock(&s.l);
                cover(true);
                run(2500);
                cover(false);
                run(500);
                asked = false;
            }
            const lasers_mode_t mode = pick(8) ? LASERS_NORMAL : pick(2) ? LASERS_FOCUS : LASERS_TEST;
            float ma[LASERS];
            for (int k = 0; k < LASERS; k++)
                ma[k] = pick(4) ? 25 + (float)pick((int)s.l.cfg.point_ma[k][s.l.cfg.points[k] - 1] - 15) : 0;
            if (!lasers_start(&s.l, mode, ma)) {
                asked = true;
                starts++;
                waiting = 1;
                begun = true;
                stops = s.l.stops;
            }
            break;
        }
        case 3: lasers_stop(&s.l); break;
        case 4: plant.open1 = pick(3) == 0; plant.open2 = pick(3) == 0; break;
        case 5: cover(true); run(pick(3000)); cover(false); break;
        case 6: plant.fault = pick(3) ? F_NONE : (fault_t)pick(F_COUNT); plant.at = pick(LASERS); break;
        case 7: plant.input_v = pick(4) ? 14.4f : 9 + 0.01f * (float)pick(700); break;
        case 8: if (!pick(3)) { power_up(); asked = begun = false; waiting = 0; } break;
        case 9: plant.jumper[pick(LASERS)] = pick(4) > 0; break;
        case 10: if (s.l.locked) { locks++; plant.fault = F_NONE; lasers_unlock(&s.l); } break;
        case 11: lasers_read_trap(&s.l); break;
        }
        for (int n = pick(4000); n > 0; n--) {
            lasers_state_t was = s.l.state;
            step();
            if (waiting && (s.l.stops != stops || (s.l.state == LASERS_ON && !s.l.start_request)))
                waiting = 0;
            waiting += waiting > 0;
            CHECK(waiting < 20000, "a start got no answer, state %s", lasers_state_text(s.l.state));
            CHECK(s.l.state != LASERS_OFF || s.l.start_request || s.l.why != WHY_NOT_STARTED || !begun, "off without a reason");
            CHECK(s.l.state < LASERS_CHECK || was >= LASERS_CHECK || asked, "started without a command");
            if (was > LASERS_CUT_TEST && s.l.state <= LASERS_CUT_TEST)
                asked = false;
            on_ms += s.l.state == LASERS_ON;
            if (plant.fault == F_NONE || plant.fault == F_LINE_MID || plant.fault == F_CURRENT_UP)
                CHECK(s.open_lit_ms < 200, "current with the cover open");
            for (int k = 0; k < LASERS; k++)
                CHECK(s.l.set_ma[k] <= laser_drivers[k].full_ma + 0.01f, "setting %.1f", s.l.set_ma[k]);
        }
        s.l.cfg = good;
    }
    printf("%.1f hours, %u starts, lasers on for %.1f hours, locked and unlocked %u times\n", s.ms / 3.6e6, (unsigned)starts,
           on_ms / 3.6e6, (unsigned)locks);
    CHECK(on_ms > 1800000 && locks > 5, "too little happened");
}
static void random1(void) { random_part(1); }
static void random2(void) { random_part(2); }
static void random3(void) { random_part(3); }

/* Stray light may rise at any moment, also while one laser is alone or just
 * after a start. */
static void stray_light(void)
{
    uint32_t longest = 0;
    for (int late = -300; late < 3000; late += 50) {
        fresh((uint64_t)(late + 1000));
        CHECK(!start(60, 80, 90), "refused");
        run(7000);
        for (int guard = 0; s.l.probing < 0 && guard < 30000; guard++)
            run(1); /* to the start of a check */
        /* one check takes 550 ms. For the negative times, take the next one */
        CHECK(s.l.state == LASERS_ON && s.l.probing >= 0, "%s", lasers_why_text(s.l.why));
        run(late < 0 ? 20000 + 550 + late : late);
        plant.fault = F_STRAY;
        uint32_t begun = s.ms;
        while (s.out.enable && s.ms - begun < 70000)
            run(1);
        longest = longest > s.ms - begun ? longest : s.ms - begun;
        CHECK(!s.out.enable && s.l.why == WHY_STRAY_LIGHT, "%d ms after a check began: still on, %s", late,
              lasers_why_text(s.l.why));
    }
    printf("around a check: off after %u ms at most\n", (unsigned)longest);
    CHECK(longest < 1600, "slow");

    fresh(8);
    CHECK(lasers_store_stray(&s.l.cfg, &s.l), "stored with the lasers off");
    start(60, 80, 90);
    run(12000);
    CHECK(!lasers_store_stray(&s.l.cfg, &s.l), "not stored");
    lasers_cfg_t with = s.l.cfg;
    printf("stored: %.4f\n", with.stray);
    /* nothing wrong: it must run on, also at other currents and when the
     * lasers were warm or cold */
    for (int i = 0; i < 6; i++) {
        lasers_stop(&s.l);
        run(2000);
        plant.warm[GREEN] = plant.warm[RED] = plant.warm[VIOLET] = (float)i;
        CHECK(!(i % 2 ? start(60, 80, 90) : start(60, 70, 80)), "refused");
        run(130000);
        CHECK(s.l.state == LASERS_ON, "%s", lasers_why_text(s.l.why));
    }
    /* it rises at any moment of a start */
    int unseen_until = 0; /* ms after all lasers reached their currents */
    longest = 0;
    for (int late = -2900; late < 2000; late += 50)
        for (int has_stored = 0; has_stored < 2; has_stored++) {
            fresh((uint64_t)(late + 5000));
            if (has_stored)
                s.l.cfg = with;
            start(60, 80, 90);
            uint32_t asked = s.ms;
            while (s.l.state != LASERS_ON && s.ms - asked < 20000)
                run(1);
            uint32_t ramp = s.ms - asked; /* the same each time */
            fresh((uint64_t)(late + 5000));
            if (has_stored)
                s.l.cfg = with;
            start(60, 80, 90);
            run((int)ramp + late);
            CHECK(s.l.state >= LASERS_ARM, "%s", lasers_why_text(s.l.why));
            plant.fault = F_STRAY;
            uint32_t begun = s.ms;
            while (s.out.enable && s.ms - begun < 30000)
                run(1);
            if (has_stored) {
                CHECK(!s.out.enable, "%d ms after the start: still on", late);
                longest = longest > s.ms - begun ? longest : s.ms - begun;
            } else {
                if (s.out.enable)
                    unseen_until = late;
            }
        }
    printf("around a start, with a stored level: off after %u ms at most. Without one, unseen if it rises until %d ms after it\n",
           (unsigned)longest, unseen_until);
    CHECK(unseen_until < 600, "seen too late");
}

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*run)(void); } parts[] = {
        {"starting", starting}, {"cover", cover_test}, {"faults", faults}, {"hold", hold}, {"no_trap_signal", no_trap_signal},
        {"red_threshold", red_threshold}, {"stray_light", stray_light},
        {"focus_and_test", focus_and_test}, {"supply", supply}, {"random1", random1}, {"random2", random2}, {"random3", random3}};
    for (unsigned i = 0; i < sizeof parts / sizeof *parts; i++)
        if (argc < 2 || !strcmp(argv[1], parts[i].name)) {
            printf("-- %s\n", parts[i].name);
            parts[i].run();
        }
    printf(checks_failed ? "%d checks failed\n" : "all passed\n", checks_failed);
    return checks_failed != 0;
}

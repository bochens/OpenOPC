/* Sensor arithmetic, settings, pump and stray light offset. */
#include "check.h"
#include "config.h"
#include "laser.h"
#include "offset.h"
#include "outside.h"
#include "pump.h"
#include "report.h"
#include "board_api.h"
#include "sensors.h"
#include "sim_wire.h"
#include "sizing.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

int checks_failed;
static char sent[2000];
bool board_write(const char *t, int len) { memcpy(sent, t, (size_t)len); sent[len] = 0; return true; }

bool board_clock_read(date_t *d) { (void)d; return false; }
bool board_clock_write(const date_t *d) { (void)d; return false; }

static uint8_t crc(const uint8_t *b)
{
    uint8_t c = 0xFF;
    for (int i = 0; i < 2; i++)
        for (int k = (c ^= b[i], 0); k < 8; k++)
            c = (uint8_t)(c & 0x80 ? c << 1 ^ 0x31 : c << 1);
    return c;
}

static void sensors(void)
{
    /* CRC example from the Sensirion data sheet: 0xBEEF gives 0x92 */
    const uint8_t beef[] = {0xBE, 0xEF};
    CHECK(crc(beef) == 0x92, "%x", crc(beef));
    uint8_t b[9] = {0x3E, 0x80, 0, 0x13, 0x88, 0, 0, 240, 0}; /* 16000, 5000 */
    float pa, t, h;
    for (int i = 0; i < 9; i += 3)
        b[i + 2] = crc(b + i);
    CHECK(sdp_parse(b, &pa, &t), "rejected");
    CHECK_NEAR(pa, 66.667, 0.001);
    CHECK_NEAR(t, 25, 0.001);
    b[1] ^= 1;
    CHECK(!sdp_parse(b, &pa, &t), "bad crc accepted");

    /* Worked example from the Bosch data sheet */
    bme_cal_t c = {.t1 = 27504, .t2 = 26435, .t3 = -1000, .p1 = 36477, .p2 = -10685,
                   .p3 = 3024, .p4 = 2855, .p5 = 140, .p6 = -7, .p7 = 15500,
                   .p8 = -14600, .p9 = 6000, .h1 = 75, .h2 = 370, .h3 = 0,
                   .h4 = 313, .h5 = 50, .h6 = 30};
    uint32_t at = 519888, ap = 415148;
    uint8_t r[8] = {(uint8_t)(ap >> 12), (uint8_t)(ap >> 4), (uint8_t)(ap << 4),
                    (uint8_t)(at >> 12), (uint8_t)(at >> 4), (uint8_t)(at << 4), 0x6A, 0};
    CHECK(bme_parse(&c, r, &t, &pa, &h), "rejected");
    CHECK_NEAR(t, 25.08, 0.01);
    CHECK_NEAR(pa, 100653.27, 0.5);
    CHECK(h > 20 && h < 60, "humidity %g", (double)h);
    uint8_t none[8] = {0x80, 0, 0, 0x80, 0, 0, 0x80, 0};
    CHECK(!bme_parse(&c, none, &t, &pa, &h), "idle sensor accepted");

    CHECK_NEAR(ntc_celsius(0.5f), 25, 0.01);
    /* beta 3435: 4.10k at 50 C */
    CHECK_NEAR(ntc_celsius(4.10f / 14.10f), 50, 0.2);
    CHECK(isnan(ntc_celsius(0.999f)) && isnan(ntc_celsius(0.001f)), "open or short");

    /* 1 cm3/s through the planned tube at 25 C and sea level */
    float dp = FLOW_R1_DEFAULT + FLOW_R2_DEFAULT;
    CHECK_NEAR(flow_cm3_s(dp * 1013.25f / 966, 25, 101325, FLOW_R1_DEFAULT, FLOW_R2_DEFAULT), 1, 1e-4);
    /* Same flow at 1500 m: the sensor reads less, the answer must not change */
    CHECK_NEAR(flow_cm3_s((FLOW_R1_DEFAULT + FLOW_R2_DEFAULT * 84500 / 101325) * 845 / 966,
                          25, 84500, FLOW_R1_DEFAULT, FLOW_R2_DEFAULT), 1, 1e-4);
    CHECK_NEAR(flow_cm3_s(-FLOW_R1_DEFAULT, 25, 96600, FLOW_R1_DEFAULT, 0), -1, 1e-3);
}

static void sizing(void)
{
    for (int k = 0; k < PARTICLE_KINDS; k++) {
        particles_t kind = (particles_t)k;
        sizing_t z;
        sizing_init(&z, kind, 0.5f, 16);
        for (float um = 0.11f; um < 11; um *= 1.07f)
            CHECK_NEAR(sizing_um(&z, 0.5f * sizing_response_na(kind, um)) / um, 1, 1e-3);
        for (int i = 0; i < BINS; i++)
            CHECK(sizing_bin(&z, 1.0001f * z.edge_na[i]) == i, "bin %d", i);
        CHECK(sizing_bin(&z, 0) == -1 && sizing_bin(&z, 1e6f) == BINS, "ends");
    }
    /* Outdoor particles reflect less light than spheres of the same small size. */
    for (float um = 0.25f; um < 0.8f; um += 0.05f) {
        float r = sizing_response_na(PARTICLES_AIR, um) / sizing_response_na(PARTICLES_SPHERES, um);
        CHECK(r > 0.6f && r < 0.9f, "%g um: %g", (double)um, (double)r);
    }
    CHECK_NEAR(concentration(600, 10, 0.98f), 61.22, 0.01);
    CHECK(isnan(concentration(1, 0, 1)), "no air");
}

static void settings(void)
{
    config_t a, b;
    config_defaults(&a);
    a.flow_target = 0.8f;
    config_seal(&a);
    CHECK(config_load(&b, &a) && b.flow_target == 0.8f, "round trip");
    /* Any single damaged byte must bring back the 130 mA default. */
    a.laser_limit_ma = 148;
    a.laser_limit_mw = 80;
    config_seal(&a);
    CHECK(config_load(&b, &a), "valid limit refused");
    for (unsigned i = 0; i < sizeof a; i++) {
        config_t d = a;
        ((uint8_t *)&d)[i] ^= 0x10;
        CHECK(!config_load(&b, &d) && b.laser_limit_ma == 130, "byte %u", i);
    }
    a.laser_limit_mw = 0; /* correct checksum, but no measured power */
    config_seal(&a);
    CHECK(!config_load(&b, &a) && b.laser_limit_ma == 130, "limit without power");
    CHECK(laser_check_limit(140, 0) && laser_check_limit(140, 39) && laser_check_limit(140, 91) &&
          laser_check_limit(151, 80) && laser_check_limit(NAN, 1), "bad limit accepted");
    CHECK(!laser_check_limit(140, 85) && !laser_check_limit(100, 0), "good limit refused");
    uint8_t blank[sizeof a];
    memset(blank, 0xFF, sizeof blank);
    CHECK(!config_load(&b, blank) && b.laser_limit_ma == 130, "blank flash");
    CHECK(config_set(&b, config_find("laser_ma"), 131) != NULL, "above limit accepted");
    CHECK(config_set(&b, config_find("flow"), NAN) != NULL, "nan accepted");
    CHECK(b.particles == PARTICLES_AIR, "default table %u", b.particles);
    CHECK(config_set(&b, config_find("particles"), PARTICLE_KINDS) != NULL, "no such table");
    CHECK(!config_set(&b, config_find("particles"), 0) && b.particles == 0, "table not set");
}

/* A pump with an uncertain strength must reach the flow without running away. */
static void pump(void)
{
    for (float gain = 0.25f; gain < 1.7f; gain *= 1.6f)
        for (float lag = 0.1f; lag < 1; lag += 0.4f) {
            pump_t p;
            pump_out_t o;
            float flow = 0, top = 0;
            int steady = -1;
            pump_init(&p);
            pump_start(&p, 1, PUMP_START_V, 0);
            pump_tick(&p, 0, 0.1f, &o);
            CHECK(!o.enable && o.set_v > 3.0f, "PUMP_SET first: %g V", (double)o.set_v);
            for (int i = 0; i < 600; i++) {
                pump_tick(&p, flow, 0.1f, &o);
                float volts = 0.6f + 56 * (0.6f / 9.76f - (o.set_v - 0.6f) / 49.2f);
                float aim = o.enable ? gain * fmaxf(0, volts - 0.6f) : 0;
                flow += (aim - flow) * (1 - expf(-0.1f / lag));
                top = fmaxf(top, flow);
                if (steady < 0 && pump_steady(&p))
                    steady = i;
            }
            CHECK(p.state == PUMP_RUNNING, "gain %g: %s", (double)gain, pump_fault_text(p.fault));
            CHECK_NEAR(flow, 1, 0.01);
            CHECK(top < 1.7f, "gain %g lag %g: overshoot %g", (double)gain, (double)lag, (double)top);
            CHECK(steady > 0 && steady < 350, "steady after %d", steady);
            for (int i = 0; i < 25; i++) /* the hose comes off */
                pump_tick(&p, 0, 0.1f, &o);
            CHECK(!o.enable && p.fault == PUMP_NO_FLOW, "kept running without flow");
            for (int i = 0; i < 50; i++)
                pump_tick(&p, 1, 0.1f, &o);
            CHECK(!o.enable, "restarted by itself");
        }
    pump_t p;
    pump_out_t o;
    pump_init(&p);
    pump_start(&p, 1, PUMP_START_V, 0);
    int on = 0;
    for (int i = 0; i < 100; i++) {
        pump_tick(&p, NAN, 0.1f, &o);
        on += o.enable;
    }
    CHECK(on <= 21 && p.fault == PUMP_NO_SENSOR, "no sensor: ran %d ticks", on);
}

/* A vane pump: turns only above stick volts, and stops again below slip. */
static void vane_pump(void)
{
    float worst = 0;
    for (float stick = 1.5f; stick < 4.4f; stick += 0.4f)
        for (float gain = 0.4f; gain < 1.3f; gain += 0.4f)
            for (float start = 2; start < 3.6f; start += 0.7f) {
                pump_t p;
                pump_out_t o;
                float flow = 0, slip = 1.2f, top = 0, over_s = 0;
                bool turns = false;
                int stalls = 0;
                pump_init(&p);
                pump_start(&p, 1, start, 0);
                for (int i = 0; i < 900; i++) {
                    pump_tick(&p, flow, 0.1f, &o);
                    float volts = 0.6f + 56 * (0.6f / 9.76f - (o.set_v - 0.6f) / 49.2f);
                    bool before = turns;
                    turns = o.enable && volts > (turns ? slip : stick);
                    stalls += before && !turns;
                    float aim = turns ? gain * (volts - 1) : 0;
                    flow += (aim - flow) * (1 - expf(-0.1f / 0.4f));
                    top = fmaxf(top, flow);
                    over_s += flow > 1.2f ? 0.1f : 0;
                }
                worst = fmaxf(worst, top);
                /* the expected pump: turns at about 2 V */
                CHECK(stick > 2.4f || start > 2.1f || top < 1.8f, "stick %g gain %g: overshoot %g",
                      (double)stick, (double)gain, (double)top);
                CHECK(over_s < 4, "stick %g gain %g start %g: %g s too fast", (double)stick,
                      (double)gain, (double)start, (double)over_s);
                CHECK(p.state == PUMP_RUNNING && stalls == 0,
                      "stick %g V gain %g start %g: %s, %d stalls", (double)stick,
                      (double)gain, (double)start, pump_fault_text(p.fault), stalls);
                CHECK_NEAR(flow, 1, 0.02);
                /* the voltage where it turned, seen up to 0.4 s late */
                CHECK(p.turned_v >= stick - 0.01f && p.turned_v < stick + 0.6f,
                      "turned at %g V, recorded %g", (double)stick, (double)p.turned_v);
            }
    printf("vane pump: highest flow while starting %.1f times the target\n", (double)worst);
    /* one that never turns: off 2 s after start_v was reached */
    pump_t p;
    pump_out_t o;
    int on = 0;
    pump_init(&p);
    pump_start(&p, 1, PUMP_START_V, 0);
    for (int i = 0; i < 100; i++) {
        pump_tick(&p, 0, 0.1f, &o);
        on += o.enable;
    }
    CHECK(on <= 31 && p.fault == PUMP_NO_FLOW, "stuck pump: on for %d ticks", on);
    CHECK(isnan(p.turned_v), "a stuck pump turned at %g V", (double)p.turned_v);
    /* filters fill up: first the warning, then it stops */
    float flow = 0, block = 1;
    int early = -1, late = -1;
    pump_init(&p);
    pump_start(&p, 1, PUMP_START_V, 0);
    for (int i = 0; i < 6000; i++) {
        pump_tick(&p, flow, 0.1f, &o);
        block += 0.0005f;
        flow += ((p.volts - 1) / block - flow) * 0.2f;
        if (early < 0 && pump_high(&p))
            early = i;
        if (late < 0 && p.fault == PUMP_OVERLOAD)
            late = i;
    }
    CHECK(early > 0 && late > early + 300, "warning after %d, stop after %d", early, late);
    CHECK(!o.enable, "still on");
}

/* Two pumps on one voltage and one flow sensor. One fails: stuck, unplugged or
 * its wire shorted. The other keeps some air moving, which must not hide it. */
static void one_of_two(void)
{
    for (float each = 0.15f; each < 0.6f; each += 0.05f)     /* cm3/s per volt */
        for (int stored = 0; stored < 2; stored++) {
            pump_t p;
            pump_out_t o;
            float flow = 0, top = 0, hot_s = 0;
            pump_init(&p);
            pump_start(&p, 1, PUMP_START_V, 0);
            for (int i = 0; i < 300; i++) {
                pump_tick(&p, flow, 0.1f, &o);
                flow += (2 * each * (p.volts - 1) - flow) * 0.2f;
            }
            float normal = p.volts;
            CHECK(pump_steady(&p), "each %g: not steady at %g V", (double)each, (double)normal);
            if (stored)
                p.normal_v = normal;
            for (int i = 0; i < 600 && p.state != PUMP_OFF; i++) {
                pump_tick(&p, flow, 0.1f, &o);
                flow += (each * (p.volts - 1) - flow) * 0.2f;
                top = fmaxf(top, p.volts);
                hot_s += p.volts > normal + PUMP_RISE_V ? 0.1f : 0;
            }
            float alone = 1 / each + 1; /* volts that one pump needs for the whole flow */
            if (alone > PUMP_MAX_V + 0.1f || (stored && alone > normal + PUMP_RISE_V + 0.1f)) {
                CHECK(p.fault == PUMP_ROSE || p.fault == PUMP_OVERLOAD, "each %g: goes on at %g V",
                      (double)each, (double)p.volts);
                CHECK(hot_s < (stored ? 9 : 15), "each %g: %g s too high", (double)each, (double)hot_s);
            } else {
                CHECK(p.fault == PUMP_OK, "each %g: %s", (double)each, pump_fault_text(p.fault));
            }
            printf("%.2f cm3/s per volt, normal %.1f V, %s: %s, up to %.1f V\n", (double)each, (double)normal,
                   stored ? "stored" : "not stored", pump_fault_text(p.fault), (double)top);
        }
    /* a stored voltage belongs to one flow */
    config_t c;
    config_defaults(&c);
    CHECK(c.pump_normal_v == 0, "stored from the start");
    config_set(&c, config_find("pump_normal"), 2.9f);
    config_set(&c, config_find("interval"), 5);
    CHECK_NEAR(c.pump_normal_v, 2.9, 0.001);
    config_set(&c, config_find("flow"), 1.2f);
    CHECK(c.pump_normal_v == 0, "kept for another flow");
}

static void offset(void)
{
    for (float stray = 0; stray < 2600; stray += 130) {
        offset_t o = {0};
        float base = 0, hi = 0;
        float lo = (REST_V / AMP_V_PER_NA + stray) / LO_NA_PER_COUNT;
        int i;
        offset_init(&o);
        for (i = 0; i < 100 && !o.ready; i++) {
            base += (o.code * 1.01f + 3 - base) * 0.98f; /* imperfect converter */
            hi = fminf(4070, fmaxf(25, 16 * lo - 15 * base));
            offset_tick(&o, hi, lo, 0.1f);
        }
        CHECK(o.ready && i < 40, "stray %g: ready %d after %d", (double)stray, o.ready, i);
        CHECK_NEAR(hi, 300, 20);
        for (i = 0; i < 300; i++) { /* slow drift by 30 nA in 30 s */
            lo += 0.1f / LO_NA_PER_COUNT;
            base += (o.code * 1.01f + 3 - base) * 0.98f;
            hi = fminf(4070, fmaxf(25, 16 * lo - 15 * base));
            CHECK(!offset_tick(&o, hi, lo, 0.1f), "relearned during drift");
        }
        CHECK_NEAR(hi, 300, 60);
    }
}

static void report(void)
{
    static report_t r;
    float v[] = {1.5f, NAN};
    report_begin(&r, "x");
    report_list(&r, "a", v, 2, 1);
    report_words(&r, "w");
    report_word(&r, "p");
    report_word(&r, "q");
    report_words_end(&r);
    report_send(&r);
    CHECK(!strcmp(sent, "{\"type\":\"x\",\"a\":[1.5,null],\"w\":[\"p\",\"q\"]}\n"), "%s", sent);
    char b[9] = {0};
    CHECK(base64(b, (const uint8_t *)"any c", 5) == 8 && !strcmp(b, "YW55IGM="), "%s", b);
}

static void dates(void)
{
    static const struct { uint32_t t; date_t d; int weekday; } known[] = {
        {1735689600, {2025, 1, 1, 0, 0, 0}, 3},     {1835395199, {2028, 2, 28, 23, 59, 59}, 1},
        {1835395200, {2028, 2, 29, 0, 0, 0}, 2},    {1835481600, {2028, 3, 1, 0, 0, 0}, 3},
        {1800000000, {2027, 1, 15, 8, 0, 0}, 5},    {4102444799, {2099, 12, 31, 23, 59, 59}, 4},
    };
    for (int i = 0; i < 6; i++) {
        date_t d = date_from_unix(known[i].t);
        CHECK(!memcmp(&d, &known[i].d, sizeof d), "%u: %d-%d-%d %d:%d:%d", known[i].t, d.year,
              d.month, d.day, d.hour, d.minute, d.second);
        CHECK(date_weekday(&d) == known[i].weekday, "%u: day %d", known[i].t, date_weekday(&d));
    }
    int last = 0;
    for (uint32_t t = CLOCK_MIN; t < CLOCK_MAX - 86399; t += 86399) {
        date_t d = date_from_unix(t);
        CHECK(unix_from_date(&d) == t, "%u", t);
        int day = d.year * 400 + d.month * 32 + d.day;
        CHECK(day >= last, "%u goes back", t);
        last = day;
    }
}

/* Calls until a good reading comes, 9 if none does */
static int outside_calls(float *t, float *h)
{
    for (int n = 1; n < 9; n++)
        if (outside_read(t, h))
            return n;
    return 9;
}

static void outside(bool sht4x)
{
    float t, h;
    sim_wire_reset();
    sim_wire.sht4x = sht4x;
    CHECK(!outside_read(&t, &h), "outside sensor, line %d", __LINE__); /* nothing was asked before */
    CHECK(outside_calls(&t, &h) <= 2, "outside sensor, line %d", __LINE__);
    CHECK_NEAR(t, 25, 0.01);
    CHECK_NEAR(h, 40, 0.01);
    sim_wire.temp_c = -12.5f;
    sim_wire.humidity = 87;
    outside_read(&t, &h); /* the reading asked for before the change */
    int before = sim_wire.bits;
    CHECK(outside_read(&t, &h), "outside sensor, line %d", __LINE__);
    CHECK(sim_wire.bits - before < 120, "outside sensor, line %d", __LINE__); /* 3 ms at 50 kHz or less */
    CHECK_NEAR(t, -12.5, 0.01);
    CHECK_NEAR(h, 87, 0.01);

    bool *trouble[] = {&sim_wire.data_shorted, &sim_wire.clock_shorted, &sim_wire.wrong_sum};
    for (int i = 0; i < 3; i++)
        for (int calls = 2; calls < 6; calls++) {
            *trouble[i] = true;
            outside_read(&t, &h);
            for (int k = 1; k < calls; k++)
                CHECK(!outside_read(&t, &h), "outside sensor, line %d", __LINE__);
            *trouble[i] = false;
            CHECK(outside_calls(&t, &h) <= 3, "outside sensor, line %d", __LINE__);
            CHECK_NEAR(t, -12.5, 0.01);
            CHECK_NEAR(h, 87, 0.01);
        }
    /* missed its address once, and still holds the reading */
    sim_wire.deaf = 1;
    CHECK(!outside_read(&t, &h), "outside sensor, line %d", __LINE__);
    for (int i = 0; i < 4; i++)
        if (outside_read(&t, &h))
            CHECK_NEAR(h, 87, 0.01);
    sim_wire.fitted = false;
    for (int i = 0; i < 5; i++) {
        before = sim_wire.bits;
        CHECK(!outside_read(&t, &h), "outside sensor, line %d", __LINE__);
        CHECK(sim_wire.bits - before < 240, "outside sensor, line %d", __LINE__); /* 6 ms */
    }
    sim_wire.fitted = true;
    CHECK(outside_calls(&t, &h) <= 3, "outside sensor, line %d", __LINE__);
    /* pulled out in the middle of a reading, at any clock pulse, and put back */
    for (int n = 0; n < 120; n++) {
        sim_wire_cut(n);
        outside_read(&t, &h);
        sim_wire.fitted = true;
        sim_wire_cut(-1);
        for (int i = 0; i < 4; i++)
            if (outside_read(&t, &h) || i == 3) {
                CHECK_NEAR(t, -12.5, 0.01);
                CHECK_NEAR(h, 87, 0.01);
            }
        CHECK(outside_read(&t, &h), "outside sensor, line %d", __LINE__);
    }
    /* exchanged for the other kind while running */
    sim_wire.sht4x = !sht4x;
    CHECK(!outside_read(&t, &h) || fabsf(h - 87) < 0.01f, "outside sensor, line %d", __LINE__);
    CHECK(outside_calls(&t, &h) <= 3, "outside sensor, line %d", __LINE__);
    CHECK_NEAR(h, 87, 0.01);
    CHECK(!sim_wire.heated, "outside sensor: its heater was switched on");
    sim_wire.fitted = false; /* so that the next sensor starts from nothing */
    outside_read(&t, &h);
    outside_read(&t, &h);
}

int main(void)
{
    sensors();
    outside(false);
    outside(true);
    sizing();
    settings();
    pump();
    vane_pump();
    one_of_two();
    offset();
    report();
    dates();
    return CHECKS_DONE();
}

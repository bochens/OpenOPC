/* The counter's program on a simulated board. */
#include "card.h"
#include "check.h"
#include "gate.h"
#include "radio.h"
#include "raw.h"
#include "results.h"
#include "sim.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define CHECK_SHARE(a, b, tol) CHECK_NEAR((a) / (b), 1, tol)
int checks_failed;

static void gate(void)
{
    static gate_t g;
    gate_clear(&g);
    for (uint64_t n = 0; n < 5000; n++)
        gate_block(&g, n * BLOCK, n % 10 < 5);
    CHECK(gate_live(&g) == 2500, "%u", gate_live(&g));
    CHECK(gate_at(&g, 4990 * BLOCK) && gate_at(&g, 4995 * BLOCK - 1) && !gate_at(&g, 4995 * BLOCK), "wrong block");
    gate_lose(&g, 4980 * BLOCK + 5, 4991 * BLOCK);
    CHECK(gate_live(&g) == 2500 - 7, "%u", gate_live(&g));
    CHECK(!gate_at(&g, 4991 * BLOCK) && gate_at(&g, 4992 * BLOCK), "lost too much or too little");
    gate_lose(&g, 4980 * BLOCK, 4991 * BLOCK);
    CHECK(gate_live(&g) == 2500 - 7, "taken back twice");
}

static void density(void)
{
    static results_t r;
    results_clear(&r);
    particle p = {.kind = FULL, .um = 0.8f, .optical_um = 0.8f, .misfit = 5};
    for (int i = 0; i < 100; i++) {
        p.flight_um = 0.8f * sqrtf(1.2f + 0.008f * (float)i); /* 1.2 to 2.0 */
        results_add(&r, &p, true);
    }
    CHECK_SHARE(results_density(&r), 1.65, 0.03);
    mass_t m = results_mass(&r, 1, 100);
    CHECK_SHARE(m.pm2_5 / 100, 0.5236 * 0.512 * 1.6 * 1.0, 0.03);
    results_clear(&r);
    p.kind = SMALL;
    p.flight_um = 0;
    p.um = p.optical_um = 0.3f;
    for (int i = 0; i < 100; i++)
        results_add(&r, &p, true);
    CHECK(isnan(results_density(&r)), "a density from nothing");
    m = results_mass(&r, 2, 1);
    CHECK_SHARE(m.pm10, 100 * 0.5236 * 0.027 * 2, 0.04);
    p.um = 0.05f;
    results_add(&r, &p, true);
    p.um = 20;
    results_add(&r, &p, true);
    CHECK(r.below == 1 && r.above == 1 && results_total(&r) == 102, "outside the classes");
}

/* Counts, mass and density of ordinary air */
static void air(void)
{
    sim_start(1);
    sim.per_s = 2000;
    sim.air.interval_s = 4;
    sim_run(0.2);
    CHECK(!sim_saw("result"), "too early: %s", sim_log);
    uint64_t made = sim.made;
    double ug = sim.made_ug;
    sim_run(4.05);
    CHECK(sim_saw("\"type\":\"result\""), "no result: %s", sim_log);
    double n = (double)(sim.made - made) / 4.05, pm = (sim.made_ug - ug) / 4.05 * 1e6;
    printf("made %.0f per cm3, found %.0f. Mass %.1f ug/m3, found PM10 %.1f. Density %.2f, found %.2f. "
           "Timed %.0f, not round %.3f, looked at %.4f, smallest %.3f um\n", n, sim_value("per_cm3"), pm,
           sim_value("pm10"), sim.density, sim_value("density"), sim_value("timed"), sim_value("not_round"),
           sim_value("looked_at"), sim_value("smallest_um"));
    CHECK_SHARE(sim_value("per_cm3"), n, 0.03);
    CHECK_SHARE(sim_value("pm10"), pm, 0.12);
    CHECK_SHARE(sim_value("density"), sim.density, 0.08);
    CHECK_SHARE(sim_value("flow_cm3_s"), 1, 0.001);
    CHECK(sim_saw("\"warnings\":[]"), "%s", sim_log);
    CHECK(sim_saw("\"utc\":\"2027-01-15T08:00:0"), "%s", sim_log);
    CHECK_SHARE(sim_value("counted_s"), sim_value("seconds"), 0.01);
    sim.air.flags = AIR_SPEED_FAR | AIR_NOT_CALIBRATED;
    sim_run(8);
    CHECK(sim_value("timed") == 0 && sim_saw("\"density\":null") && sim_value("density_used") == 1.65, "%s", sim_log);
    CHECK(sim_saw("not calibrated") && sim_saw("air speed far off"), "%s", sim_log);
    sim.air.sample_cm3_s = NAN;
    sim_run(8);
    CHECK(sim_saw("\"per_cm3\":null") && sim_value("per_cm3") != sim_value("per_cm3"), "%s", sim_log);
}

/* Too many particles for the processor: the time is cut, not the concentration. */
static void dense(void)
{
    static const int looks[] = {1, -4, -12};
    for (int i = 0; i < 3; i++) {
        sim_start(5);
        sim.per_s = 20000;
        sim.um = 0.25;
        sim.looks_per_block = looks[i];
        sim_run(0.3);
        uint64_t made = sim.made;
        sim_run(4);
        double n = (double)(sim.made - made) / 4;
        printf("%.0f per s, main loop at 1/%d: found %.0f, looked at %.3f of the time\n", n, abs(looks[i]),
               sim_value("per_cm3"), sim_value("looked_at"));
        CHECK_SHARE(sim_value("per_cm3"), n, 0.04);
        CHECK((sim_value("looked_at") < 0.9) == sim_saw("some of the time was left out"), "%s", sim_log);
    }
}

/* The control processor drops TRIG when a moment does not count. */
static void trig(void)
{
    sim_start(9);
    sim.per_s = 3000;
    sim.um = 0.3;
    sim.air.interval_s = 2;
    sim_run(0.2);
    for (int i = 0; i < 100; i++) {
        sim.trig = i & 1;
        sim_run(0.02);
    }
    sim_run(0.1);
    CHECK_SHARE(sim_value("per_cm3"), 3000, 0.05);
    CHECK_SHARE(sim_value("counted_s"), 1.05, 0.12);
    sim.trig = false;
    sim_run(4);
    CHECK(sim_value("counted_s") == 0 && isnan(sim_value("per_cm3")), "%s", sim_log);
    CHECK(sim_saw("\"bin_counts\":[0,0,0,0,0,0,0,0,0,0"), "counted: %s", sim_log);
    /* The converters stop and start again. */
    sim.air.measuring = 0;
    sim_run(0.3);
    sim_clear();
    sim_run(3);
    CHECK(!sim_saw("result"), "a result nobody wants: %s", sim_log);
}

/* Results and raw signals on the card */
static void files(void)
{
    static char text[1 << 18];
    static uint8_t raw[1 << 20];
    for (int slow = 0; slow < 2; slow++) {
        sim_start(3);
        sim.per_s = 2000;
        sim.um = 1;
        sim.card_wait_ms = slow ? 40 : 0;
        sim_run(5);
        sim_host("status");
        printf("card busy for %d ms at each write: found %.0f per cm3, looked at %.3f, raw signals kept %.0f, lost %.0f\n",
               sim.card_wait_ms, sim_value("per_cm3"), sim_value("looked_at"), sim_value("raw_kept"), sim_value("raw_lost"));
        CHECK_SHARE(sim_value("per_cm3"), 2000, 0.06);
        CHECK(sim_value("raw_kept") > 700, "%s", sim_log);
        CHECK(sim_value("looked_at") > 0.98, "%s", sim_log);
        sim_from_control(LINK_LINE, "{\"type\":\"event\",\"what\":\"hello\"}\n", 33);
        sim_run(0.1);
        sim_from_control(LINK_CLOSE, NULL, 0); /* the supply fails */
        sim.air_on = false;
        sim_run(0.5);
        long n = sim_file("OPC00001.TXT", text, sizeof text - 1);
        CHECK(n > 1000 && strstr(text, "hello") && strstr(text, "\"type\":\"result\""), "%ld bytes", n);
        n = sim_file("OPC00001.R01", raw, sizeof raw);
        CHECK(n > 100000, "%ld bytes", n);
        int records = 0, elsewhere = 0; /* a much brighter neighbour is rare */
        for (long i = 0; i < n && i < (long)sizeof raw - 5000; records++) {
            raw_head_t h;
            int16_t s[RAW_MOST][SENSORS];
            memcpy(&h, raw + i, sizeof h);
            if (memcmp(h.mark, "TRIO", 4) || h.bytes != sizeof h + h.samples * sizeof s[0]) {
                CHECK(false, "record %d is broken", records);
                break;
            }
            memcpy(s, raw + i + sizeof h, h.samples * sizeof s[0]);
            int best = 0;
            for (int k = 0; k < h.samples; k++)
                if (s[k][VIOLET] > s[best][VIOLET])
                    best = k;
            /* The strongest one there, or as strong: a neighbour can be close */
            int here = 0;
            for (int k = h.violet_at - 1; k <= h.violet_at + 1; k++)
                here = s[k][VIOLET] > here ? s[k][VIOLET] : here;
            elsewhere += here < 0.6 * s[best][VIOLET];
            CHECK(h.one_in == 10 && h.unix_s >= 1800000000u, "head");
            CHECK(fabsf(h.um - 1) < 0.15f || h.kind != FULL, "%g um", (double)h.um);
            i += h.bytes;
        }
        CHECK(records > 60 && elsewhere <= records / 50, "%d records, %d with the signal elsewhere", records, elsewhere);
    }
    /* A card with too little room for raw signals still takes the results. */
    sim_start(4);
    sim_run(0);
    sim.per_s = 1000;
    sim.card_blocks = 0; /* pulled out */
    sim_run(1.5);
    CHECK(sim_saw("\"type\":\"result\""), "%s", sim_log);
}

static void link(void)
{
    sim_start(6);
    sim_run(0.5);
    CHECK(sim.sensors_n > 40 && sim.sensors.samples > 1000000, "%u, %u", sim.sensors_n, sim.sensors.samples);
    CHECK_SHARE(sim.sensors.stray, 300.0 / trio_design.limit, 0.02);
    sim_host("laser on 66 80 90");
    CHECK(!strcmp(sim.command, "laser on 66 80 90"), "%s", sim.command);
    char longest[400];
    memset(longest, 'x', sizeof longest);
    longest[399] = 0;
    sim_host(longest);
    CHECK(sim_saw("line too long") && !strcmp(sim.command, "laser on 66 80 90"), "%s", sim.command);
    sim_from_control(LINK_LINE, "{\"type\":\"ok\"}\n", 14);
    sim_run(0.01);
    CHECK(sim_saw("{\"type\":\"ok\"}\n"), "%s", sim_log);
    sim_host("status");
    CHECK(sim_saw("\"type\":\"counter\"") && !strcmp(sim.command, "status"), "%s", sim_log);
    sim.air_on = false;
    sim_run(1.5);
    CHECK(sim_saw("stopped answering"), "%s", sim_log);
    sim_clear();
    sim_run(2);
    CHECK(!sim_saw("result") && !sim_saw("stopped"), "%s", sim_log);
    sim_host("start");
    CHECK(sim_saw("does not answer"), "%s", sim_log);
    sim.air_on = true;
    sim_run(1.5);
    CHECK(sim_saw("answers again") && sim_saw("result"), "%s", sim_log);
}

static void no_card(void)
{
    sim_start(7);
    sim.card_blocks = 0;
    sim.per_s = 500;
    sim_run(2.5);
    sim_host("status");
    CHECK(sim_saw("\"card\":\"none\"") && sim_value("results_lost") == 0 && sim_value("raw_kept") == 0, "%s", sim_log);
    sim.usb = false;
    sim_run(2);
    sim.usb = true;
    sim_run(1);
    CHECK(sim_value("results_lost") == 2, "%s", sim_log);
}

/* Is this word on the screen, in this font? */
static bool shown(const font_t *f, const char *word, bool white)
{
    static picture_t want;
    draw_clear(&want);
    draw_text(&want, f, 0, 0, LEFT, BLACK, word);
    int wide = text_width(f, word), tall = f->tall;
    for (int y = 0; y + tall <= TALL; y++)
        for (int x = 0; x + wide <= WIDE; x++) {
            bool same = true;
            for (int j = 0; j < tall && same; j++)
                for (int i = 0; i < wide && same; i++) {
                    bool dot = !(sim.screen[2 + (y + j) * (WIDE / 8 + 2) + (x + i) / 8] >> ((x + i) % 8) & 1);
                    same = (dot != white) == (want.black[j][i / 8] >> (i % 8) & 1);
                }
            if (same)
                return true;
        }
    return false;
}

static void push(unsigned button)
{
    sim.buttons = button;
    sim_run(0.06);
    sim.buttons = 0;
    sim_run(0.12);
}

static void screen(void)
{
    sim_start(10);
    sim.per_s = 2000;
    sim_run(1.3);
    CHECK(sim.screen[0] >> 2 == 0 && sim.screen[0] & 1 && sim.screen[1] == 1 && sim.screen[1 + 52] == 2, "bad message");
    uint32_t n = sim.pictures;
    uint8_t turn = sim.screen[0];
    sim_run(1);
    CHECK(sim.pictures - n == 1 && sim.screen[0] != turn, "%u pictures in a second", sim.pictures - n);
    char pm[16];
    snprintf(pm, sizeof pm, sim_value("pm10") < 9.995 ? "%.2f" : sim_value("pm10") < 99.95 ? "%.1f" : "%.0f", sim_value("pm10"));
    sim.air.measuring = 0; /* the last result stays */
    sim_run(1.1);
    snprintf(pm, sizeof pm, sim_value("pm10") < 9.995 ? "%.2f" : sim_value("pm10") < 99.95 ? "%.1f" : "%.0f", sim_value("pm10"));
    CHECK(shown(&font_middle, pm, false), "PM10 of %s is not on the screen", pm);
    CHECK(shown(&font_small, "Stopped", true) && shown(&font_bold, "Start", false), "state");
    static const char *const title[] = {"Sizes", "Air", "Instrument", "Wireless", "Calibrate", "Particles"};
    for (int i = 0; i < 6; i++) {
        for (int k = 0; k < (i == 5 ? STEP_ROWS : 1); k++)
            push(2);
        CHECK(shown(&font_bold, title[i], true), "page %s", title[i]);
        if (i == 1)
            CHECK(shown(&font_bold, "40 %", false), "humidity");
        if (i == 2)
            CHECK(shown(&font_bold, "8.6 GB free", false) || shown(&font_bold, "8.5 GB free", false), "card space");
    }
    sim.air.flags = AIR_NO_OUTSIDE;
    sim_run(1.1);
    CHECK(shown(&font_small, "Outside air sensor not plugged in", false), "no word about the missing sensor");
    static const char fault[] = "{\"type\":\"event\",\"what\":\"stopped\",\"message\":\"the fan does not turn\"}\n";
    sim_from_control(LINK_LINE, fault, sizeof fault - 1);
    sim.air.state = STATE_FAULT;
    sim_run(1.2);
    CHECK(shown(&font_middle, "Stopped by a fault", true) && shown(&font_bold, "the fan does not turn", true), "fault");
    sim.air_on = false;
    sim_run(2.2);
    CHECK(shown(&font_small, "The laser processor does not answer", false) && !shown(&font_bold, "Start", false), "silence");
}

static void buttons(void)
{
    sim_start(11);
    sim.air.measuring = 0;
    sim.buttons = 7; /* held at power-up */
    sim_run(0.5);
    sim.buttons = 0;
    sim_run(0.5);
    CHECK(!*sim.command && sim.screen_light && shown(&font_bold, "Particles", true), "a held button did something");
    push(1); /* the control processor gives no permission, as with an open cover */
    sim_run(3);
    sim.air.state = STATE_PERMIT; /* and an old press must not start anything later */
    sim_run(2);
    CHECK(!*sim.command, "%s without permission", sim.command);
    sim.air.state = 0;
    sim_run(0.2);
    sim.buttons = 1;
    sim_run(0.1);
    sim.air.state = STATE_PERMIT;
    sim_run(0.2);
    sim.buttons = 0;
    CHECK(!strcmp(sim.command, "start"), "button 1 does not start: %s", sim.command);
    *sim.command = 0;
    sim.air.state = STATE_PERMIT | STATE_BUSY;
    sim.air.measuring = 1;
    sim_run(1.2);
    CHECK(shown(&font_bold, "Stop", false), "label");
    push(1); /* the control processor stops by itself */
    sim.air.state = 0;
    sim_run(1);
    sim.air.state = STATE_PERMIT;
    sim_run(1);
    CHECK(!*sim.command, "%s after a stop", sim.command);
    /* on the wireless page it only allows */
    sim.air.state = 0;
    sim.air.measuring = 0;
    sim_run(0.2);
    for (int i = 0; i < 4; i++)
        push(2);
    CHECK(shown(&font_bold, "Allow start", false), "label");
    push(1);
    sim.air.state = STATE_PERMIT;
    sim_run(1);
    CHECK(!*sim.command, "%s from the wireless page", sim.command);
    push(4);
    CHECK(shown(&font_middle, "Not possible", true) && !sim.radio && sim.screen_light, "radio without a password");
    for (int i = 0; i < 1 + STEP_ROWS; i++)
        push(2);
    push(4);
    CHECK(!sim.screen_light, "light");
    sim.air.starts_in_s = 8;
    int lit = 0;
    for (int i = 0; i < 100; i++) {
        sim_run(0.02);
        lit += sim.screen_light;
    }
    CHECK(lit > 35 && lit < 65, "the light does not blink before a start: %d", lit);
    CHECK(shown(&font_middle, "Lasers on in 8 s", true), "no countdown");
    sim.air.starts_in_s = 0;
    sim_run(0.3);
    CHECK(!sim.screen_light, "light stays on");
}

/* ---- guided calibration, with this file as the control processor ---- */

static link_guide_t guide;
static link_calibration_t kept;

static void tell(void)
{
    guide.version = kept.version = LINK_VERSION;
    sim_from_control(LINK_GUIDE, &guide, sizeof guide);
    sim_from_control(LINK_CALIBRATION, &kept, sizeof kept);
    sim_run(0.1);
}

/* For pictures of the pages: SCREENS=folder */
static void picture(const char *name)
{
    sim_run(1.1);
    char file[200];
    if (!getenv("SCREENS"))
        return;
    snprintf(file, sizeof file, "%s/%s.pbm", getenv("SCREENS"), name);
    FILE *f = fopen(file, "wb");
    if (!f)
        return;
    fprintf(f, "P4\n%d %d\n", WIDE, TALL);
    for (int y = 0; y < TALL; y++)
        for (int x = 0; x < WIDE; x += 8) {
            uint8_t b = sim.screen[2 + y * (WIDE / 8 + 2) + x / 8], out = 0;
            for (int i = 0; i < 8; i++)
                out |= (uint8_t)(!(b >> i & 1) << (7 - i));
            fputc(out, f);
        }
    fclose(f);
}

/* Button 1, and the control processor permits it */
static void press1(const char *want)
{
    *sim.command = 0;
    sim.air.state = 0;
    push(1);
    CHECK(!*sim.command, "%s before the permission", sim.command);
    sim.air.state = STATE_PERMIT;
    sim_run(0.2);
    CHECK(!strcmp(sim.command, want), "\"%s\", not \"%s\"", sim.command, want);
    sim.air.state = 0;
    sim_run(0.2);
}

static void begin_steps(uint64_t seed)
{
    sim_start(seed);
    sim.air.measuring = 0;
    sim.air.flags = AIR_NO_FLOW;
    memset(&guide, 0, sizeof guide);
    memset(&kept, 0, sizeof kept);
    kept.gap[0] = kept.gap[1] = 1;
    for (int k = 0; k < COLOURS * SENSORS; k++)
        kept.gain[k / SENSORS][k % SENSORS] = 1;
    sim_run(0.3);
    tell();
}

static void read_share(int laser, int pin, float share)
{
    guide.job = GUIDE_AIM;
    guide.laser = (uint32_t)laser;
    guide.pin = (uint32_t)pin;
    guide.state = GUIDE_WORKING;
    tell();
    sim_run(1.1);
    CHECK(shown(&font_middle, "Measuring", false), "not measuring");
    guide.state = GUIDE_DONE;
    guide.share = share;
    guide.passed = pin == PIN_BLANK || (share >= AIM_EDGE(pin) && share <= 1 - AIM_EDGE(pin));
    guide.have_ref |= 1u << laser;
    if (pin && guide.passed)
        guide.done |= AIM_BIT((unsigned)laser, (unsigned)pin);
    tell();
    sim_run(1.1);
}

static void aiming(void)
{
    begin_steps(20);
    for (int i = 0; i < 5; i++)
        push(2);
    CHECK(shown(&font_bold, "Calibrate", true) && shown(&font_bold, "Aim the green laser", true), "no list");
    picture("list");
    press1("forbid"); /* no meaning here, so it is taken back */
    push(4);
    CHECK(shown(&font_bold, "Aim green", true) && shown(&font_bold, "Step 1 of 3: Blank pin (no groove)", false), "step 1");
    picture("aim-1");
    push(2);
    CHECK(shown(&font_bold, "Step 1 of 3: Blank pin (no groove)", false), "on without the first reading");
    static const char *const name[3] = {"green", "red", "violet"};
    char t[60];
    for (int k = 0; k < 3; k++) {
        snprintf(t, sizeof t, "aim %s blank", name[k]);
        press1(t);
        read_share(k, PIN_BLANK, 1);
        CHECK(shown(&font_middle, "Full light stored", false), "full light");
        push(2);
        snprintf(t, sizeof t, "Step 2 of 3: Fit the pin with %d groove%s", k + 1, k ? "s" : "");
        CHECK(shown(&font_bold, t, false), "%s", t);
        snprintf(t, sizeof t, "aim %s height", name[k]);
        press1(t);
        static const struct { float share; uint32_t turn; const char *words; } high[] = {
            {0.02f, TURN_HOUR, "Both screws 1 hour anticlockwise"}, {0.95f, TURN_HALF, "Both screws half an hour clockwise"},
            {0.05f, TURN_NUDGE, "Both screws one nudge anticlockwise"}, {0.98f, TURN_FRONT, "Front screw alone, one nudge"},
            {0.8f, TURN_HOUR, "Next step."}};
        for (int i = 0; i < 5; i++) {
            guide.turn = high[i].turn;
            read_share(k, PIN_HEIGHT, high[i].share);
            CHECK(shown(&font_bold, high[i].words, false), "%s", high[i].words);
            if (!k && i == 2)
                picture("aim-2-nudge");
            if (!k && i == 4)
                picture("aim-2-done");
        }
        push(2);
        CHECK(shown(&font_bold, "Step 3 of 3: Fit the centre pin", false) && !shown(&font_bold, "Done", false), "an old reading on a new step");
        snprintf(t, sizeof t, "aim %s centre", name[k]);
        press1(t);
        read_share(k, PIN_CENTRE, 0.9f);
        CHECK(shown(&font_bold, "Sheet too far to the front", false), "front");
        if (!k)
            picture("aim-3");
        read_share(k, PIN_CENTRE, 0.1f);
        CHECK(shown(&font_bold, "Sheet too far to the back", false), "back");
        guide.was_far = !k;
        read_share(k, PIN_CENTRE, 0.45f);
        *sim.command = 0;
        if (!k) { /* back to the height once more */
            picture("aim-3-done");
            CHECK(shown(&font_bold, "Then check the height pin", false), "far off");
            push(2);
            CHECK(shown(&font_bold, "Step 2 of 3: Fit the pin with 1 groove", false), "not back at the height");
            read_share(k, PIN_HEIGHT, 0.4f);
            guide.was_far = 0;
            push(2);
        }
        push(2);
    }
    CHECK(!strcmp(sim.command, "aim end"), "%s", sim.command);
    CHECK(shown(&font_bold, "Test the air flow", true), "not at the next step");
    push(4);
    press1("flow test");
    guide.job = GUIDE_FLOW;
    static const struct { float flow; const char *words; } flow[] = {{80, "Too little air"}, {150, "Too much air"}, {125, "Passed"}};
    for (int i = 0; i < 3; i++) {
        guide.flow = flow[i].flow;
        guide.speed = 1;
        guide.passed = i == 2;
        tell();
        sim_run(1.1);
        CHECK(shown(&font_bold, flow[i].words, false), "%s", flow[i].words);
        if (i == 0)
            picture("flow");
    }
    /* the press is not taken */
    push(1);
    sim_run(2);
    CHECK(shown(&font_middle, "Not possible", true) && !strcmp(sim.command, "flow test"), "no word about the cover");
    /* after a power cut in the middle */
    begin_steps(21);
    guide.aim_step = 1 + PINS * RED + PIN_HEIGHT;
    sim_start(22);
    sim.air.measuring = 0;
    sim_run(0.3);
    tell();
    sim_run(1.1);
    CHECK(shown(&font_bold, "Aim red", true) && shown(&font_bold, "Step 2 of 3: Fit the pin with 2 grooves", false), "forgotten");
}

/* One run on the page, to its end */
static void run_balls(int ball, double per_s, double dust)
{
    sim.ball = ball;
    sim.dust = dust;
    sim.per_s = per_s;
    press1("start");
    sim.air.state = STATE_BUSY;
    sim.air.measuring = 1;
    *sim.command = 0;
    for (int i = 0; i < 1900 && strcmp(sim.command, "stop"); i++)
        sim_run(0.1);
    CHECK(!strcmp(sim.command, "stop"), "no end");
    sim.air.measuring = 0;
    sim.air.state = 0;
    sim.per_s = 0;
    sim_run(1.3);
}

static void balls(void)
{
    static const int big = 5, small = 1; /* 1 um and 0.6 um */
    begin_steps(23);
    guide.done = DONE_AIM | DONE_FLOW;
    for (int i = 0; i < 9; i++)
        push(2);
    CHECK(shown(&font_bold, "Check with test spheres", true), "row");
    push(4);
    tell();
    CHECK(shown(&font_middle, "1.0 " MICRO "m", false), "size");
    picture("spheres-1");
    sim.gap[0] = 1.09;
    sim.gap[1] = 0.92;
    for (int k = 0; k < COLOURS * SENSORS; k++)
        sim.gain[k / SENSORS][k % SENSORS] = 0.7 + 0.6 * sim_random();
    run_balls(big + 1, 300, 0.1);
    CHECK(sim_saw("\"type\":\"calibration\"") && sim_saw("\"passed\":false") && sim_saw("\"spheres_um\":1.00"), "%s", strstr(sim_log, "\"calibration\""));
    picture("spheres-2");
    CHECK(sim.stored_n == 0, "stored by itself");
    push(2);
    CHECK(sim.stored_n == 1 && sim.stored.done == DONE_SPHERES, "%d", sim.stored_n);
    picture("spheres-3");
    for (int k = 0; k < 2; k++)
        CHECK_SHARE((double)sim.stored.gap[k], sim.gap[k], 0.01);
    for (int c = 0; c < COLOURS; c++)
        for (int k = 0; k < SENSORS; k++)
            if (c == BLUE || k != VIOLET)
                CHECK_SHARE((double)sim.stored.gain[c][k], sim.gain[c][k], (double)trio_spheres.log_height[big][c][k] > 4 ? 0.06 : 0.5);
    kept = sim.stored;
    kept.done = guide.done |= DONE_SPHERES;
    tell();
    /* and spheres of another size agree */
    while (!shown(&font_middle, "0.6 " MICRO "m", false))
        push(2);
    sim_clear();
    run_balls(small + 1, 300, 0.1);
    CHECK(sim_saw("\"passed\":true"), "%s", strstr(sim_log, "\"calibration\""));
    CHECK(sim.stored_n == 2 && sim.stored.done == DONE_CHECKED, "not told");
    CHECK(shown(&font_bold, "Passed for 0.6 " MICRO "m", false), "passed");
    picture("spheres-4");
    guide.done |= DONE_CHECKED;
    tell();
    /* another size on the bottle than on the screen */
    sim_clear();
    run_balls(big + 1, 300, 0.1);
    CHECK(sim_saw("spheres of another size") && shown(&font_bold, "These look like 1.0 " MICRO "m spheres.", false), "%s", strstr(sim_log, "\"calibration\""));
    /* hardly any spheres, and mostly dust */
    sim_clear();
    run_balls(small + 1, 0.5, 0);
    CHECK(sim_saw("Too few spheres"), "%s", strstr(sim_log, "\"calibration\""));
    picture("spheres-5");
    sim_clear();
    run_balls(small + 1, 2000, 0.97);
    CHECK(sim_saw("Too many other") || sim_saw("Too few"), "%s", strstr(sim_log, "\"calibration\""));
    CHECK(sim.stored_n == 2, "stored something bad");
    /* a stop by hand */
    press1("start");
    sim.air.state = STATE_BUSY;
    sim.air.measuring = 1;
    sim.per_s = 100;
    sim_run(2);
    CHECK(shown(&font_middle, "Measuring spheres", false), "not running");
    sim.air.state = 0;
    sim.air.measuring = 0;
    sim_run(1.3);
    CHECK(shown(&font_small, "Size on the bottle", false), "not back");
}

static void from_radio(const char *text)
{
    while (*text)
        counter_radio_byte(*text++);
    sim_run(0.02);
}

static void wireless(void)
{
    sim_start(12);
    sim_run(0.3);
    from_radio("stop\n");
    CHECK(!*sim.command && !sim.radio, "the radio is heard though it is off");
    static const char *const bad[] = {"wireless on short", "wireless on with a space in it", "wireless on", "wirelesson abcdefghijklm"};
    for (int i = 0; i < 4; i++) {
        sim_clear();
        sim_host(bad[i]);
        CHECK(sim_saw("\"error\"") && !sim.radio, "%s", bad[i]);
    }
    sim_clear();
    sim_host("wireless on correct-horse-9");
    CHECK(!strstr(sim.radio_log, "password"), "sent before the radio listens");
    from_radio("hello\n");
    CHECK(sim.radio && sim_saw("\"ok\"") && strstr(sim.radio_log, "password correct-horse-9\n"), "%s", sim.radio_log);
    CHECK(!*sim.command, "the password went to the control processor: %s", sim.command);
    from_radio("ready\njoined\n");
    sim_run(1.5);
    CHECK(strstr(sim.radio_log, "\"type\":\"result\""), "no live results");
    /* what may pass, and all that may not */
    static const char *const good[] = {"start", "stop", "status", "get", "time 1800000000"};
    for (int i = 0; i < 5; i++) {
        *sim.command = 0;
        from_radio(good[i]);
        from_radio("\n");
        CHECK(!strcmp(sim.command, good[i]), "%s became %s", good[i], sim.command);
    }
    static const char *const no[] = {"laser on 66 80 90", "laser unlock", "set green_ma 100", "set autostart 1", "save", "defaults",
        "pump on", "start ", " start", "Start", "start\r", "start;laser on 1 1 1", "time 18000000000", "time 1800000000 x",
        "time -800000000", "wireless off", "wireless on another-password", "laser test 60 60 60 resistors", "wireless load", "store program", "aim green blank", "aim end", "flow test", "forbid", "",
        "startstartstartstartstartstartstartstartstartstartstartstartstartstartstart"};
    for (unsigned i = 0; i < sizeof no / sizeof *no; i++) {
        *sim.command = 0;
        from_radio(no[i]);
        from_radio("\n");
        CHECK(!*sim.command && sim.radio, "\"%s\" got through as \"%s\"", no[i], sim.command);
    }
    /* any bytes at all */
    for (int i = 0; i < 300000; i++) {
        *sim.command = 0;
        counter_radio_byte((char)(sim_random() < 0.1 ? 10 : 256 * sim_random()));
        CHECK(!*sim.command || radio_allows(sim.command), "%s", sim.command);
    }
    char file[4096] = "";
    sim_run(3);
    sim_file("OPC00001.TXT", file, sizeof file - 1);
    CHECK(!strstr(file, "correct-horse"), "the password is on the card");
    CHECK(!sim.radio_loads && !sim.stores, "a new program over wireless");
    sim_host("store program");
    sim_run(0.1);
    CHECK(sim.stores == 1 && !strcmp(sim.command, "stop") && sim_saw("stored, starts"), "not stored");
    sim_host("wireless load");
    CHECK(sim.radio_loads == 1 && !sim.radio && !strcmp(sim.command, "stop"), "no way to load the radio");
    sim_host("wireless on correct-horse-9");
    sim_host("wireless off");
    CHECK(!sim.radio, "still on");
    *sim.command = 0;
    from_radio("\nstop\n");
    CHECK(!*sim.command, "heard though it is off");
}

static int sixty_four(char c)
{
    static const char sign[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const char *p = c ? strchr(sign, c) : NULL;
    return p ? (int)(p - sign) : -1;
}

/* Puts the pieces in the radio's text together. Returns the end. */
static long pieces(char *to, long most, long at)
{
    const char *p = sim.radio_log;
    long said;
    static const char begin[] = "{\"type\":\"piece\",\"name\":\"OPC00001.TXT\",\"at\":";
    while ((p = strstr(p, begin))) {
        p += sizeof begin - 1;
        CHECK(sscanf(p, "%ld", &said) == 1 && said == at, "a piece at %ld, not %ld", said, at);
        p = strstr(p, "\"data\":\"") + 8;
        for (; *p != '"'; p += 4) {
            int a = sixty_four(p[0]), b = sixty_four(p[1]), c = sixty_four(p[2]), d = sixty_four(p[3]);
            CHECK(a >= 0 && b >= 0 && at + 3 < most, "broken text");
            to[at++] = (char)(a << 2 | b >> 4);
            if (c >= 0)
                to[at++] = (char)(b << 4 | c >> 2);
            if (d >= 0)
                to[at++] = (char)(c << 6 | d);
        }
    }
    return at;
}

static void download(void)
{
    static char got[1 << 18], real[1 << 18];
    sim_start(13);
    sim_run(30);
    from_radio("files\n");
    sim_host("wireless on correct-horse-9");
    from_radio("hello\nready\n");
    from_radio("files\n");
    sim_run(0.5);
    CHECK(!strstr(sim.radio_log, "\"file"), "files for nobody");
    from_radio("joined\nfiles\n");
    sim_run(0.5);
    CHECK(strstr(sim.radio_log, "\"file\",\"name\":\"OPC00001.TXT\",\"bytes\":") && strstr(sim.radio_log, "files_end"),
          "%s", sim.radio_log);
    memset(sim.radio_log, 0, sizeof sim.radio_log);
    from_radio("file OPC00001.TXT\n");
    sim_run(4);
    CHECK(strstr(sim.radio_log, "\"file_end\""), "no end");
    CHECK(strstr(sim.radio_log, "\"type\":\"result\""), "no results meanwhile");
    long n = pieces(got, sizeof got, 0), all = sim_file("OPC00001.TXT", real, sizeof real);
    CHECK(n > 5000 && n <= all && !memcmp(got, real, (size_t)n), "%ld bytes of %ld", n, all);
    CHECK(sim.radio_lost == 0, "%u texts lost", sim.radio_lost);
    /* go on in the middle */
    memset(sim.radio_log, 0, sizeof sim.radio_log);
    from_radio("file OPC00001.TXT 1001\n");
    sim_run(4);
    memset(got, 0, sizeof got);
    n = pieces(got, sizeof got, 1001);
    CHECK(n > 5000 && !memcmp(got + 1001, real + 1001, 4000), "a different middle");
    static const char *const no[] = {"file ../OPC00001.TXT", "file RAW00001.BIN", "file OPC00001.TXT -1", "file OPC00001.TXT 1 2",
        "file OPC0001.TXT", "file", "file OPC00001.TXT 9999999999", "files x", "file OPC00001.TXTX"};
    for (unsigned i = 0; i < sizeof no / sizeof *no; i++) {
        memset(sim.radio_log, 0, sizeof sim.radio_log);
        *sim.command = 0;
        from_radio(no[i]);
        from_radio("\n");
        CHECK(strstr(sim.radio_log, "not allowed") && !*sim.command, "%s", no[i]);
    }
    /* a file that isn't there, no end after "stop" and "left", and none without a card */
    memset(sim.radio_log, 0, sizeof sim.radio_log);
    from_radio("file OPC00007.TXT\n");
    sim_run(0.5);
    CHECK(strstr(sim.radio_log, "can't read OPC00007.TXT"), "%s", sim.radio_log);
    from_radio("file OPC00001.TXT\nfile stop\n");
    sim_run(0.5);
    from_radio("file OPC00001.TXT\nleft\n");
    sim_run(0.5);
    CHECK(!strstr(sim.radio_log, "\"piece\""), "it goes on");
    from_radio("joined\n");
    sim.card_blocks = 0;
    sim_run(12);
    from_radio("files\n");
    sim_run(0.2);
    CHECK(strstr(sim.radio_log, "can't read the card"), "%s", sim.radio_log);
}

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*run)(void); } parts[] = {
        {"gate", gate}, {"density", density}, {"air", air}, {"dense", dense}, {"trig", trig},
        {"files", files}, {"link", link}, {"no_card", no_card}, {"screen", screen}, {"buttons", buttons}, {"wireless", wireless}, {"download", download}, {"aiming", aiming}, {"balls", balls}};
    int ran = 0;
    for (unsigned i = 0; i < sizeof parts / sizeof *parts; i++)
        if (argc < 2 || !strcmp(argv[1], parts[i].name)) {
            printf("-- %s\n", parts[i].name);
            parts[i].run();
            ran++;
        }
    CHECK(ran, "no such part");
    return CHECKS_DONE();
}

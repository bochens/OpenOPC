#include "instrument.h"
#include "air.h"
#include "board_api.h"
#include "card.h"
#include "climate.h"
#include "clock.h"
#include "config.h"
#include "merge.h"
#include "report.h"
#include "sensors.h"
#include "sizing.h"
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PULSE_RING 256u        /* at 3000 per cm3 it lasts for 30 ms */
#define RAW_RING 8u
#define BURST_BLOCKS 2
#define BURST_LEN (BURST_BLOCKS * CAPTURE_BLOCK)
#define BURST_LINE 64          /* samples per line of text */
#define SLOW_MS 1000u
#define DEAD_MS 100u
#define COVER_RETRY_MS 1000u
/* Pulse and burst lines leave this much room in the queue, for one result. */
#define KEEP_FREE 2400
#define COVER_OPEN_MS 20u
#define FAN_WAIT_MS 3000u      /* SIG_BIG also needs 1.5 s after power-up */
#define SETTLE_MIN_MS 2000u
#define SETTLE_MAX_MS 20000u
#define AUTOSTART_MS 5000u
/* The finding filter lowers a 10 us scatter signal to about this share of its height. */
#define FIND_LOSS 0.84f
/* The channels change over at 0.12 uA. Then SIG_HI is at 2400 of 4095 counts
 * and still far from its end. */
#define HI_FULL_COUNTS 2390
#define LO_FULL_COUNTS (MERGE_FULL - 100)
/* Only scatter signals this far above the threshold have a good length. */
#define CLEAR 2.5f
/* Unlikely air speeds, as a share of the stored one */
#define AIR_SLOW 0.6f
#define AIR_FAST 1.5f
#define AIR_MAX_AGE (60ULL * DET_SAMPLE_HZ)

typedef enum { M_IDLE, M_FAN, M_LASER, M_SETTLE, M_COUNT } measure_t;
typedef enum { P_OFF, P_LIST, P_RAW } pulse_mode_t;

static struct {
    config_t cfg;
    laser_t laser;
    sizing_t sizing;

    /* converter interrupt */
    detector_t det;
    merge_t merge;
    capture_t cap;
    volatile bool relearn;
    volatile bool was_open; /* the cover, since the last start */
    volatile uint32_t blocks;
    pulse_t pulses[PULSE_RING];
    volatile uint32_t pulse_in, pulse_out, pulses_lost;
    raw_pulse_t raws[RAW_RING];
    volatile uint32_t raw_in, raw_out, raws_lost;
    volatile pulse_mode_t pulse_mode;
    int pulse_port, burst_port;
    uint16_t burst[BURST_LEN][3];
    volatile int burst_blocks;   /* still to fill */
    int burst_sent;              /* samples sent, -1 = no burst */

    /* timer interrupt */
    volatile uint32_t ms;
    uint32_t seen_blocks, seen_ms;
    volatile bool samples_alive;
    volatile float jp1_v;
    volatile bool jp1_fresh, want_jp1;

    /* main loop */
    measure_t measuring;
    uint32_t state_ms, slow_ms;
    laser_state_t shown_laser;
    uint32_t shown_stops;
    card_state_t shown_card;
    bool fan_on, fault, autostart;
    float v5, air_temp, board_temp, air_pa;
    bool hot;
    bool clock_ok;               /* the clock was set */
    char later[4][COMMAND_MAX];  /* commands that came while the card was busy */
    int later_port[4], later_n;
    counts_t counts;
    scatter_t scatter;           /* with a good length, for the air speed */
    float air_from_na, air_to_na, clear_na;
    float width, share;          /* median scatter signal, and the air speed from it */
    uint64_t last_width_sample, estimate_sample;
    float light;                 /* share of the stored light, for the sizes */
    uint64_t start_samples, start_busy, end_samples, end_busy;
    uint32_t start_lost, end_lost, start_lines_lost, results_lost;
    bool cover_stored;           /* what flash says about must_see_open */
    bool cover_failed;
    uint32_t cover_ms;
} s;

static report_t rep;

/* ---- settings ---- */

static float threshold_na(void);

static void set_scale(float light)
{
    s.light = light;
    float scale = s.cfg.size_scale * light;
    particles_t kind = (particles_t)s.cfg.particles;
    sizing_init(&s.sizing, kind, scale, s.cfg.gain_ratio);
    s.air_from_na = scale * sizing_response_na(kind, AIR_FROM_UM);
    s.air_to_na = scale * sizing_response_na(kind, AIR_TO_UM);
}

static void apply_config(void)
{
    detector_cfg_t c = {
        .threshold_sigma_x16 = (uint16_t)(s.cfg.threshold_sigma * 16),
        .threshold_min = (int32_t)(s.cfg.threshold_min_na * s.cfg.gain_ratio /
                                   LO_NA_PER_COUNT * DET_FIND_GAIN * FIND_LOSS),
        .hi_full = HI_FULL_COUNTS,
        .lo_full = LO_FULL_COUNTS,
        /* Scatter signals of 7 to 27 us have 4.5 to 17 us of area / height. The
         * largest particles are thicker than the light and scatter for longer. */
        .width_min_x16 = 56,
        .width_max_x16 = 48 * 16,
        .length_max = 400,
    };
    uint32_t key = board_lock();
    s.det.cfg = c;
    s.laser.cfg = s.cfg.laser;
    board_unlock(key);
    set_scale(1);
}

void instrument_init(void)
{
    memset(&s, 0, sizeof s);
    config_load(&s.cfg, board_stored_config());
    detector_cfg_t none = {.threshold_sigma_x16 = 96, .length_max = 400};
    detector_init(&s.det, &none);
    merge_init(&s.merge);
    capture_init(&s.cap);
    card_init();
    s.cover_stored = board_cover_needed();
    laser_init(&s.laser, &s.cfg.laser, s.cover_stored);
    apply_config();
    s.burst_sent = -1;
    s.v5 = s.air_temp = s.board_temp = s.air_pa = s.width = s.share = NAN;
    /* Not after a restart by the watchdog: that came from a fault. */
    s.autostart = s.cfg.autostart && board_power_up();
    board_port(PORT_ALL);
}

/* ---- interrupts ---- */

void instrument_samples(const uint16_t *hi, const uint16_t *lo, const uint16_t *big)
{
    static uint16_t low[CAPTURE_BLOCK];
    pulse_t found[48];
    const uint16_t *h, *l;
    if (s.relearn) {
        s.relearn = false;
        detector_relearn(&s.det);
    }
    int rest = s.det.n ? (int)detector_lo_level(&s.det) : MERGE_DARK;
    merge_run(&s.merge, lo, big, low, CAPTURE_BLOCK, rest);
    capture_block(&s.cap, hi, low, &h, &l);
    int n = detector_run(&s.det, h, l, CAPTURE_BLOCK, found, 48);
    for (int i = 0; i < n; i++) {
        if (s.pulse_in - s.pulse_out < PULSE_RING) {
            s.pulses[s.pulse_in % PULSE_RING] = found[i];
            s.pulse_in++;
        } else {
            s.pulses_lost++;
        }
        if (s.pulse_mode == P_RAW)
            capture_want(&s.cap, &found[i]);
    }
    while (s.raw_in - s.raw_out < RAW_RING &&
           capture_next(&s.cap, &s.raws[s.raw_in % RAW_RING]))
        s.raw_in++;
    if (s.burst_blocks > 0) {
        uint16_t(*to)[3] = &s.burst[(BURST_BLOCKS - s.burst_blocks) * CAPTURE_BLOCK];
        for (int i = 0; i < CAPTURE_BLOCK; i++) {
            to[i][0] = hi[i];
            to[i][1] = lo[i];
            to[i][2] = big[i];
        }
        s.burst_blocks--;
    }
    s.blocks++;
}

void instrument_ms(laser_in_t *in, laser_out_t *out)
{
    s.ms++;
    if (s.blocks != s.seen_blocks) {
        s.seen_blocks = s.blocks;
        s.seen_ms = s.ms;
    }
    s.samples_alive = s.ms - s.seen_ms < DEAD_MS;
    in->detector_alive = s.samples_alive;
    in->detector_na = (detector_lo_level(&s.det) - MERGE_DARK) * STEADY_NA_PER_COUNT;
    in->jp1_fresh = s.jp1_fresh;
    in->jp1_v = s.jp1_v;
    laser_tick(&s.laser, in, out);
    if (s.laser.state == LASER_OFF && s.laser.open_ms >= COVER_OPEN_MS)
        s.was_open = true;
    if (!out->want_jp1)
        s.jp1_fresh = false;
    s.want_jp1 = out->want_jp1;
}

void instrument_cover_interrupt(bool loop) { laser_cover_interrupt(&s.laser, loop); }

/* ---- messages ---- */

static void say(const char *type, const char *msg)
{
    report_begin(&rep, type);
    report_text(&rep, "message", msg);
    report_send(&rep);
}

/* To both ports and the card, whoever asked last */
static void event(const char *what, const char *msg)
{
    board_port(PORT_ALL);
    report_begin(&rep, "event");
    report_text(&rep, "what", what);
    report_text(&rep, "message", msg);
    report_send(&rep);
}

/* Particles at the edge of the air stream scatter less light than average, and noise
 * takes off some more. So all are found only this far above the threshold. */
#define ALL_FOUND 1.2f

/* Height of a pulse that just reaches the threshold */
static float threshold_na(void)
{
    return (float)s.det.threshold_on * LO_NA_PER_COUNT / s.cfg.gain_ratio / DET_FIND_GAIN / FIND_LOSS;
}

static float noise_na(void) { return detector_noise(&s.det) * LO_NA_PER_COUNT / s.cfg.gain_ratio; }

/* Seconds since power-up. The count of samples lasts for ages, that of
 * milliseconds only for 49 days. */
static double clock_s(void)
{
    uint32_t key = board_lock();
    uint64_t n = s.det.samples;
    board_unlock(key);
    return (double)n / DET_SAMPLE_HZ;
}

static void report_time(void)
{
    char utc[24] = "";
    uint32_t t = clock_now();
    s.clock_ok = t != 0;
    if (t) {
        date_t d = date_from_unix(t);
        snprintf(utc, sizeof utc, "%04d-%02d-%02dT%02d:%02d:%02dZ", d.year, d.month, d.day,
                 d.hour, d.minute, d.second);
    }
    report_num(&rep, "time_s", clock_s(), 1);
    report_num(&rep, "unix_s", t ? (double)t : NAN, 0);
    report_text(&rep, "utc", utc);
}

/* ---- measuring ---- */

/* The request is read first: the timer may take it up in between, and then
 * the state read afterwards is no longer OFF. */
static bool laser_is_off(void)
{
    bool asked = s.laser.start_request;
    return !asked && s.laser.state == LASER_OFF;
}

static void enter(measure_t m)
{
    s.measuring = m;
    s.state_ms = board_ms();
}

static void fan_run(bool on)
{
    s.fan_on = on;
    board_fan(on);
}

static void stop_all(void)
{
    laser_stop(&s.laser);
    board_laser_kill();
    fan_run(false);
    enter(M_IDLE);
}

static void abort_measuring(const char *why)
{
    stop_all();
    s.fault = true;
    event("measurement stopped", why);
}

/* Remember where the converter is: a result ends here. */
static void mark_end(void)
{
    uint32_t key = board_lock();
    s.end_samples = s.det.samples;
    s.end_busy = s.det.busy;
    s.end_lost = s.pulses_lost + s.det.lost;
    board_unlock(key);
}

/* The next result starts where the last one ended, so that no pulse is left
 * out while a line is written. */
static void begin_interval(void)
{
    /* Less light than stored makes every pulse smaller. */
    float light = s.laser.light;
    set_scale(light > 0.4f && light < 1.3f ? light : 1);
    s.clear_na = CLEAR * threshold_na();
    s.start_samples = s.end_samples;
    s.start_busy = s.end_busy;
    s.start_lost = s.end_lost;
    s.start_lines_lost = s.raws_lost + s.cap.lost;
    counts_clear(&s.counts);
}

/* Returns false if there is no room now. */
static bool list_pulse(const pulse_t *p, const raw_pulse_t *raw)
{
    char line[460];
    float na = sizing_na(&s.sizing, p);
    int n = snprintf(line, 100, "P,%.0f,%.3f,%.3f,%.1f,%u,", (double)p->start, (double)na,
                     (double)sizing_um(&s.sizing, na), p->width_x16 / 16.0, p->flags);
    if (raw) {
        /* hi and lo follow each other in the struct */
        _Static_assert(offsetof(raw_pulse_t, lo) ==
                           offsetof(raw_pulse_t, hi) + sizeof raw->hi, "gap");
        _Static_assert(100 + (4 * CAPTURE_LEN + 2) / 3 * 4 < sizeof line, "line too short");
        n += base64(line + n, (const uint8_t *)raw->hi, 4 * CAPTURE_LEN);
    }
    line[n++] = '\n';
    board_port(s.pulse_port);
    int room = board_write_room();
    bool sent = room >= n + KEEP_FREE && board_write(line, n);
    board_port(PORT_ALL);
    return sent || room < 0; /* nobody listens: forget it */
}

static void take_pulse(const pulse_t *p)
{
    counts_add(&s.counts, &s.sizing, p);
    if (!(p->flags & (PULSE_TOO_LARGE | PULSE_TOO_SHORT | PULSE_TOO_LONG))) {
        float na = sizing_na(&s.sizing, p);
        if (na > s.air_from_na && na < s.air_to_na && na > s.clear_na) {
            if (s.scatter.all && p->start - s.last_width_sample >= AIR_MAX_AGE)
                scatter_clear(&s.scatter);
            if (scatter_add(&s.scatter, (float)p->width_x16 / 16.0f))
                s.last_width_sample = p->start;
        }
    }
    if (s.pulse_mode == P_LIST)
        s.raws_lost += !list_pulse(p, NULL);
}

/* Pulses go into the current result if they began before its end. While a
 * result is being written, the ones after it wait. */
static void drain_pulses(uint64_t end)
{
    while (s.pulse_out != s.pulse_in) {
        const pulse_t *p = &s.pulses[s.pulse_out % PULSE_RING];
        if (p->start >= end)
            break;
        take_pulse(p);
        s.pulse_out++;
    }
}

/* Also called while the memory card is busy. The laser waits only 0.5 s for
 * the reading of its jumper. */
void instrument_drain(void)
{
    if (s.want_jp1 && !s.jp1_fresh) {
        s.jp1_v = board_read_jp1_v();
        s.jp1_fresh = true;
    }
    drain_pulses(UINT64_MAX);
}

static bool flow_stale(void)
{
    return !isnan(s.width) && s.end_samples - s.estimate_sample >= AIR_MAX_AGE;
}

static void result_warnings(uint32_t total, float live)
{
    report_words(&rep, "warnings");
    if (!s.cfg.size_calibrated)
        report_word(&rep, "size not calibrated");
    if (!(s.cfg.scatter_us > 0))
        report_word(&rep, "flow not calibrated");
    else if (isnan(s.share))
        report_word(&rep, "air speed not known yet: too few particles");
    else if (flow_stale())
        report_word(&rep, "air speed is an old value: too few particles, or the fan stands still");
    else if (s.share < AIR_SLOW)
        report_word(&rep, "air much too slow: is the inlet blocked, or the fan standing still?");
    else if (s.share > AIR_FAST)
        report_word(&rep, "air much too fast: is the instrument in the wind?");
    if (threshold_na() * ALL_FOUND > s.sizing.edge_na[0])
        report_word(&rep, "too noisy: smallest particles are missed");
    if (s.counts.spikes > 20 && s.counts.spikes > total / 20)
        report_word(&rep, "many pulses rejected as too short");
    if (live < 0.9f)
        report_word(&rep, "many overlapping particles");
    if (s.laser.hold == HOLD_AT_LIMIT)
        report_word(&rep, "less laser light: too warm, or the laser is ageing. Sizes are corrected for it");
    if (s.laser.stray_drifted)
        report_word(&rep, "stray light differs from setup");
    if (isnan(s.air_temp) || isnan(s.air_pa))
        report_word(&rep, "no temperature or pressure: a sensor does not answer");
    if (s.hot)
        report_word(&rep, "too hot: above 75 C on the board. Let it cool");
    if (s.v5 < 4.6f)
        report_word(&rep, "supply voltage low");
    if (card_state() == CARD_FAULT || card_state() == CARD_FULL)
        report_word(&rep, "memory card does not take data");
    if (card_state() == CARD_READY && !s.clock_ok)
        report_word(&rep, "clock not set: send the time");
    if (s.end_lost != s.start_lost)
        report_word(&rep, "pulses lost");
    if (s.pulse_mode != P_OFF && s.raws_lost + s.cap.lost != s.start_lines_lost)
        report_word(&rep, "not every pulse was sent");
    report_words_end(&rep);
}

static void send_result(void)
{
    uint64_t samples = s.end_samples - s.start_samples, busy = s.end_busy - s.start_busy;
    drain_pulses(s.end_samples);

    const counts_t *c = &s.counts;
    float seconds = (float)samples / DET_SAMPLE_HZ;
    float width = scatter_median(&s.scatter);
    if (!isnan(width)) {
        s.width = width;
        s.estimate_sample = s.last_width_sample;
        s.share = s.cfg.scatter_us > 0 ? air_share(s.cfg.scatter_us, width) : NAN;
        scatter_clear(&s.scatter);
    }
    float flow = s.cfg.flow_cm3_s * (isnan(s.share) ? 1 : s.share);
    float volume = flow * seconds;
    float live = samples ? 1.0f - (float)busy / (float)samples : 0;
    float bins[BINS], counts[BINS], sum = 0, squares = 0;
    uint32_t total = c->above;
    for (int i = 0; i < BINS; i++) {
        counts[i] = (float)c->bin[i];
        bins[i] = inlet_factor[i] * concentration(c->bin[i], volume, live);
        sum += bins[i];
        squares += counts[i] * inlet_factor[i] * inlet_factor[i];
        total += c->bin[i];
    }
    sum += concentration(c->above, volume, live);
    squares += (float)c->above;
    board_port(PORT_ALL);
    report_begin(&rep, "result");
    report_time();
    report_num(&rep, "seconds", seconds, 2);
    report_num(&rep, "per_cm3", sum, 3);
    report_num(&rep, "per_cm3_error", concentration(1, volume, live) * sqrtf(squares), 3);
    report_text(&rep, "size_table", s.sizing.table->name);
    report_list(&rep, "edges_um", bin_edges_um, BINS + 1, 2);
    report_list(&rep, "bins_per_cm3", bins, BINS, 3);
    report_list(&rep, "bin_counts", counts, BINS, 0);
    report_num(&rep, "below", c->below, 0);
    report_num(&rep, "above", c->above, 0);
    report_num(&rep, "spikes", c->spikes, 0);
    report_num(&rep, "too_long", c->too_long, 0);
    report_num(&rep, "air_c", s.air_temp, 1);
    report_num(&rep, "board_c", s.board_temp, 1);
    report_num(&rep, "pressure_hpa", s.air_pa / 100, 1);
    report_num(&rep, "flow_cm3_s", flow, 3);
    report_num(&rep, "scatter_us", s.width, 2);
    report_num(&rep, "flow_age_s", isnan(s.width) ? NAN : (double)(s.end_samples - s.estimate_sample) / DET_SAMPLE_HZ, 2);
    report_num(&rep, "live", live, 4);
    report_num(&rep, "light", s.laser.light, 3);
    report_num(&rep, "laser_ma", s.laser.current_ma, 2);
    report_num(&rep, "laser_c", s.laser.temp_c, 1);
    report_num(&rep, "stray_na", s.laser.stray_na, 1);
    report_num(&rep, "noise_na", noise_na(), 4);
    report_num(&rep, "smallest_um", sizing_um(&s.sizing, threshold_na()), 2);
    report_num(&rep, "gain_ratio", c->ratio_n >= 20 ? c->hi_sum / c->lo_sum : NAN, 2);
    report_num(&rep, "supply_v", s.v5, 2);
    report_num(&rep, "results_lost", s.results_lost, 0);
    result_warnings(total, live);
    if (!report_send(&rep) && board_write_room() >= 0)
        s.results_lost++;
}

static void next_interval(void)
{
    s.v5 = board_read_5v();
    begin_interval();
}

static void poll_measuring(void)
{
    uint32_t t = board_ms() - s.state_ms;
    if (s.measuring == M_IDLE)
        return;
    if (s.measuring == M_FAN && s.was_open) { /* closing it must not bring light */
        abort_measuring("the cover is open, or was opened");
        return;
    }
    if (s.measuring >= M_LASER && laser_is_off()) {
        abort_measuring(laser_reason_text(s.laser.reason));
        return;
    }
    switch (s.measuring) {
    case M_IDLE:
        break;
    case M_FAN:
        if (t >= FAN_WAIT_MS) {
            const char *e = laser_start(&s.laser, LASER_MODE_NORMAL, 0);
            if (e)
                abort_measuring(e);
            else
                enter(M_LASER);
        }
        break;
    case M_LASER:
        if (s.laser.state == LASER_ON) {
            s.relearn = true;
            enter(M_SETTLE);
        }
        break;
    case M_SETTLE:
        if (t > SETTLE_MIN_MS && !s.relearn && detector_ready(&s.det)) {
            instrument_drain(); /* pulses from before */
            mark_end();
            next_interval();
            scatter_clear(&s.scatter);
            s.width = s.share = NAN;
            enter(M_COUNT);
            event("counting", "");
        } else if (t > SETTLE_MAX_MS) {
            abort_measuring("detector level did not settle");
        }
        break;
    case M_COUNT:
        mark_end();
        if ((double)(s.end_samples - s.start_samples) >= (double)s.cfg.interval_s * DET_SAMPLE_HZ) {
            send_result();
            next_interval();
        }
        break;
    }
}

/* ---- main loop ---- */

static void poll_slow(uint32_t now)
{
    uint8_t raw[6];
    if (now - s.slow_ms < SLOW_MS)
        return;
    s.slow_ms = now;
    if (!board_read_pressure(raw) || !bmp581_parse(raw, &s.board_temp, &s.air_pa))
        s.board_temp = s.air_pa = NAN;
    s.air_temp = air_celsius(thermistor_c(board_read_thermistor()), s.board_temp, s.cfg.board_warmth);
    s.hot = too_hot(s.hot, s.board_temp);
    card_spare(s.hot);
}

static const char *start_measuring(void)
{
    if (s.measuring != M_IDLE)
        return "already measuring";
    if (!laser_is_off())
        return "laser is on: switch it off first";
    if (!(s.cfg.laser.ref_ma > 0))
        return "no light stored yet: see laser setup";
    s.fault = false;
    s.was_open = false;
    fan_run(true);
    enter(M_FAN);
    return NULL;
}

static void poll_autostart(uint32_t now)
{
    if (!s.autostart || now < AUTOSTART_MS)
        return;
    s.autostart = false;
    if (s.measuring != M_IDLE)
        return;
    const char *e = start_measuring();
    event("autostart", e ? e : "");
}

static void poll_card(void)
{
    card_poll();
    if (card_state() == s.shown_card)
        return;
    s.shown_card = card_state();
    event("memory card", card_state_text(s.shown_card));
}

static void poll_events(void)
{
    /* Counting the stops also catches one that came and went between polls.
     * Read once and before the state: a stop that comes later is then still
     * new in the next round. */
    uint32_t stops = s.laser.stops;
    laser_state_t now = s.laser.state;
    bool stopped = stops != s.shown_stops;
    if (now == LASER_OFF ? stopped : now == LASER_ON && s.shown_laser != LASER_ON) {
        if (now == LASER_OFF) {
            s.fault |= s.laser.reason > LASER_TIME_UP;
            event("laser off", laser_reason_text(s.laser.reason));
        } else {
            event("laser on", "");
        }
    }
    s.shown_laser = now;
    s.shown_stops = stops;
}

/* Keep must_see_open in flash. It is cleared only after that was stored. */
static void poll_cover(uint32_t now)
{
    if (!laser_is_off() || (s.cover_failed && now - s.cover_ms < COVER_RETRY_MS))
        return;
    bool needed = s.laser.must_see_open && !s.laser.seen_open;
    if (needed != s.cover_stored) {
        if (!board_store_cover_needed(needed)) {
            if (!s.cover_failed)
                event("memory fault", "could not store the state of the cover switches");
            s.cover_failed = true;
            s.cover_ms = now;
            return;
        }
        s.cover_failed = false;
        s.cover_stored = needed;
    }
    s.laser.must_see_open = needed;
}

static void poll_burst(void)
{
    char line[24 + 4 * (BURST_LINE * 6 / 3 + 1)];
    if (s.burst_sent < 0 || s.burst_blocks > 0)
        return;
    board_port(s.burst_port);
    while (s.burst_sent < BURST_LEN) {
        int n = snprintf(line, 20, "B,%d,", s.burst_sent);
        n += base64(line + n, (const uint8_t *)s.burst[s.burst_sent], BURST_LINE * 6);
        line[n++] = '\n';
        if (board_write_room() < n + KEEP_FREE || !board_write(line, n)) {
            board_port(PORT_ALL);
            return; /* no room now, go on in the next round */
        }
        s.burst_sent += BURST_LINE;
    }
    s.burst_sent = -1;
    event("burst done", "");
}

void instrument_poll(void)
{
    uint32_t now = board_ms();
    board_port(PORT_ALL);
    poll_cover(now);
    poll_measuring(); /* before the pulses: it says where a result ends */
    instrument_drain();
    while (s.raw_out != s.raw_in) {
        const raw_pulse_t *r = &s.raws[s.raw_out % RAW_RING];
        if (!list_pulse(&r->pulse, r))
            break; /* wait. If it lasts, s.cap.lost counts the ones missed */
        s.raw_out++;
    }
    poll_slow(now);
    poll_autostart(now);
    poll_events();
    poll_burst();
    poll_card();
    for (int i = 0; i < s.later_n; i++)
        instrument_command(s.later[i], s.later_port[i]);
    s.later_n = 0;
    /* steady: counting. Blinking: something is wrong */
    board_light(s.fault ? now & 512 : s.measuring == M_COUNT);
}

/* ---- commands ---- */

static const char help[] =
    "# start | stop            fan, laser and counting\n"
    "# status                  everything at a glance\n"
    "# laser setup MA          fixed current, to find the light to store\n"
    "# laser store | clear     store today's light and stray light, or forget them\n"
    "# laser on | off          hold the stored light, with all checks\n"
    "# laser focus MA          30 s, 6 to 16 mA, jumper JP1 off\n"
    "# laser test MA resistor  47 ohm in place of the laser, 10 minutes\n"
    "# fan on | off\n"
    "# flow CM3_S              while counting: what a flow meter at the inlet shows\n"
    "# time SECONDS            set the clock: seconds since 1970 (date +%s)\n"
    "# pulses off|list|raw     send every pulse, raw adds its samples\n"
    "# burst                   send 2048 samples in a row\n"
    "# get | set NAME VALUE | save | defaults\n";

static void send_status(void)
{
    static const char *const names[] = {"idle", "starting fan", "starting laser",
                                        "settling", "counting"};
    const laser_t *l = &s.laser;
    report_begin(&rep, "status");
    report_text(&rep, "version", FIRMWARE_VERSION);
    report_time();
    report_text(&rep, "state", names[s.measuring]);
    report_text(&rep, "size_table", s.sizing.table->name);
    report_text(&rep, "laser", laser_state_text(l->state));
    if (l->state == LASER_OFF) {
        report_text(&rep, "laser_reason", laser_reason_text(l->reason));
        report_bool(&rep, "open_cover_once", l->must_see_open);
    }
    report_num(&rep, "laser_ma", l->current_ma, 2);
    report_num(&rep, "laser_limit_ma", laser_limit_ma(&s.cfg.laser), 1);
    report_num(&rep, "laser_threshold_ma", l->threshold_ma, 2);
    if (l->state == LASER_ON) {
        report_bool(&rep, "jp1_fitted", l->jumper_on);
        report_num(&rep, "monitor_v", l->monitor_v, 3);
        report_num(&rep, "light", l->light, 3);
        report_text(&rep, "light_hold", laser_hold_text(l->hold));
        report_num(&rep, "stray_na", l->stray_na, 1);
        report_bool(&rep, "stray_drifted", l->stray_drifted);
    }
    report_num(&rep, "laser_c", l->temp_c, 1);
    report_num(&rep, "air_c", s.air_temp, 1);
    report_num(&rep, "board_c", s.board_temp, 1);
    report_num(&rep, "pressure_hpa", s.air_pa / 100, 1);
    report_bool(&rep, "fan", s.fan_on);
    report_num(&rep, "supply_v", board_read_5v(), 2);
    report_num(&rep, "hi_level", detector_hi_level(&s.det), 0);
    report_num(&rep, "lo_level", MERGE_TOP - detector_lo_level(&s.det), 0);
    report_num(&rep, "big_level", s.merge.big_rest_q / 65536.0, 0);
    report_num(&rep, "noise_na", noise_na(), 4);
    report_num(&rep, "smallest_um", sizing_um(&s.sizing, threshold_na()), 2);
    report_num(&rep, "pulse_lines_lost", s.raws_lost + s.cap.lost, 0);
    report_text(&rep, "card", card_state_text(card_state()));
    if (card_state() == CARD_READY)
        report_num(&rep, "card_file", card_file_number(), 0);
    report_send(&rep);
}

static const char not_number[] = "give plain numbers, such as: 22";

/* The whole word must be a number: "22mA" is not. */
static bool number(const char *w, float *v)
{
    char *end;
    *v = strtof(w, &end);
    return end != w && !*end && isfinite(*v);
}

static const char *laser_command(char **w, int n)
{
    if (n >= 2 && !strcmp(w[1], "off")) {
        stop_all();
        return NULL;
    }
    if (s.measuring != M_IDLE)
        return "measuring: stop first";
    float ma = 0;
    s.fault = false;
    if (n == 2 && !strcmp(w[1], "on"))
        return laser_start(&s.laser, LASER_MODE_NORMAL, 0);
    if (n == 3 && !strcmp(w[1], "focus"))
        return number(w[2], &ma) ? laser_start(&s.laser, LASER_MODE_FOCUS, ma) : not_number;
    if (n == 3 && !strcmp(w[1], "setup"))
        return number(w[2], &ma) ? laser_start(&s.laser, LASER_MODE_SETUP, ma) : not_number;
    if (n >= 3 && !strcmp(w[1], "test")) {
        if (n != 4 || strcmp(w[3], "resistor"))
            return "no laser fitted, 47 ohm in its place, then: laser test MA resistor";
        return number(w[2], &ma) ? laser_start(&s.laser, LASER_MODE_TEST, ma) : not_number;
    }
    if (n == 2 && !strcmp(w[1], "store")) {
        const char *e = laser_store(&s.laser, &s.cfg.laser);
        if (!e)
            apply_config();
        return e;
    }
    if (n == 2 && !strcmp(w[1], "clear")) {
        if (!laser_is_off())
            return "laser is on: switch it off first";
        s.cfg.laser.ref_ma = 0;
        apply_config();
        return NULL;
    }
    return "try: help";
}

static const char *flow_command(const char *word)
{
    float v;
    if (!number(word, &v) || !(v >= AIR_MIN_CM3_S && v <= AIR_MAX_CM3_S))
        return "give the flow in cm3/s, 0.5 to 6";
    if (s.measuring != M_COUNT || isnan(s.width))
        return "needs: start, and a result with scatter_us in it";
    if (flow_stale())
        return "needs a recent scatter_us measurement";
    s.cfg.flow_cm3_s = v;
    s.cfg.scatter_us = s.width;
    s.share = 1;
    return NULL;
}

static const char *run(char **w, int n, int port)
{
    if (!strcmp(w[0], "laser"))
        return laser_command(w, n);
    if (!strcmp(w[0], "start"))
        return start_measuring();
    if (!strcmp(w[0], "stop")) {
        stop_all();
        s.fault = s.autostart = false;
        return NULL;
    }
    if (!strcmp(w[0], "fan") && n == 2) {
        if (s.measuring != M_IDLE)
            return "measuring: stop first";
        fan_run(!strcmp(w[1], "on"));
        return NULL;
    }
    if (!strcmp(w[0], "flow") && n == 2)
        return flow_command(w[1]);
    if (!strcmp(w[0], "time") && n == 2) {
        char *end;
        unsigned long long t = strtoull(w[1], &end, 10);
        if (*end || t < CLOCK_MIN || t > CLOCK_MAX)
            return "give the seconds since 1970, as from: date +%s";
        if (!clock_set((uint32_t)t))
            return "the clock does not run: its crystal is missing or broken";
        event("time set", "");
        return NULL;
    }
    if (!strcmp(w[0], "pulses") && n == 2) {
        s.pulse_port = port;
        s.pulse_mode = !strcmp(w[1], "raw") ? P_RAW : !strcmp(w[1], "list") ? P_LIST : P_OFF;
        return NULL;
    }
    if (!strcmp(w[0], "burst")) {
        if (s.burst_sent >= 0)
            return "busy";
        s.burst_port = port;
        s.burst_sent = 0;
        s.burst_blocks = BURST_BLOCKS;
        return NULL;
    }
    if (!strcmp(w[0], "set") && n == 3) {
        const config_item_t *it = config_find(w[1]);
        float v;
        if (!it || !number(w[2], &v))
            return "try: get";
        if (s.measuring != M_IDLE)
            return "measuring: stop first";
        const char *e = config_set(&s.cfg, it, v);
        if (!e)
            apply_config();
        return e;
    }
    if (!strcmp(w[0], "save") || !strcmp(w[0], "defaults")) {
        /* Writing flash holds up the processor for some 25 ms. */
        if (!laser_is_off() || s.measuring != M_IDLE)
            return "stop first";
        if (w[0][0] == 'd') {
            config_defaults(&s.cfg);
            apply_config();
            return NULL;
        }
        config_seal(&s.cfg);
        return board_store_config(&s.cfg, sizeof s.cfg) ? NULL : "could not store";
    }
    return "try: help";
}

void instrument_command(char *line, int port)
{
    char *w[5];
    int n = 0;
    for (char *t = strtok(line, " \t\r\n"); t && n < 5; t = strtok(NULL, " \t\r\n"))
        w[n++] = t;
    if (!n)
        return;
    poll_events(); /* a stop just before this command must still be told */
    board_port(port);
    if (!strcmp(w[0], "help")) {
        board_write(help, sizeof help - 1);
    } else if (!strcmp(w[0], "status")) {
        send_status();
    } else if (!strcmp(w[0], "get")) {
        report_begin(&rep, "settings");
        for (int i = 0; i < config_item_count; i++)
            report_num(&rep, config_items[i].name, (double)config_get(&s.cfg, &config_items[i]), 3);
        report_num(&rep, "stored_ma", s.cfg.laser.ref_ma, 2);
        report_num(&rep, "stored_threshold_ma", s.cfg.laser.threshold_ma, 2);
        report_num(&rep, "stored_laser_c", s.cfg.laser.ref_c, 0);
        report_num(&rep, "stored_monitor_v", s.cfg.laser.light_v, 3);
        report_num(&rep, "stored_slope", s.cfg.laser.slope, 4);
        report_num(&rep, "stored_stray_na", s.cfg.laser.stray_na, 1);
        report_num(&rep, "stored_flow_cm3_s", s.cfg.flow_cm3_s, 3);
        report_num(&rep, "stored_scatter_us", s.cfg.scatter_us, 2);
        report_send(&rep);
    } else {
        const char *e = run(w, n, port);
        board_port(port); /* run may have sent an event */
        say(e ? "error" : "ok", e ? e : "");
    }
    board_port(PORT_ALL);
}

bool instrument_busy_room(void) { return s.later_n < (int)(sizeof s.later / sizeof *s.later); }

void instrument_busy_command(const char *line, int port)
{
    char a[8] = "", b[8] = "";
    sscanf(line, "%7s %7s", a, b);
    if (!strcmp(a, "stop") || (!strcmp(a, "laser") && !strcmp(b, "off"))) {
        s.later_n = 0; /* what came before must not start the laser again */
        stop_all();
    }
    snprintf(s.later[s.later_n], COMMAND_MAX, "%s", line);
    s.later_port[s.later_n++] = port;
}

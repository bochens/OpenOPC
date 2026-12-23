#include "instrument.h"
#include "board_api.h"
#include "card.h"
#include "clock.h"
#include "config.h"
#include "offset.h"
#include "outside.h"
#include "pump.h"
#include "report.h"
#include "sensors.h"
#include "sizing.h"
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PULSE_RING 256u
#define RAW_RING 32u
#define BURST_BLOCKS 8
#define BURST_LEN (BURST_BLOCKS * CAPTURE_BLOCK)
#define BURST_LINE 64          /* samples per line of text */
#define FAST_MS 100u           /* flow, pump, stray light */
#define DEAD_MS 100u
#define COVER_RETRY_MS 1000u
#define AUTOSTART_MS 5000u
#define CARD_WAIT_MS 15000u     /* a card should have been found by then */
/* Pulse and burst lines leave this much room in the USB queue, for one result
 * and a few short messages. */
#define KEEP_FREE 2048
#define COVER_OPEN_MS 20u
#define FLOW_WAIT_MS 40000u
#define SETTLE_MIN_MS 3000u    /* the laser's own stray light check needs 2 s */
#define SETTLE_MAX_MS 20000u
/* Zero test: filtered air first has to push out the room air that is still in
 * the hose, the filter and the counter. */
#define FLUSH_MS 60000u
#define ZERO_MINUTES 10.0f
#define ZERO_MOST_MINUTES 1440.0f
#define ZERO_ALLOWED_S 300.0f  /* one false count in this time is allowed */
/* The finding filter lowers an 18 us pulse to about 81% of its height. */
#define FIND_LOSS 0.81f
#define HI_FULL_COUNTS 3900
#define LO_FULL_COUNTS 3950

typedef enum { M_IDLE, M_PUMP, M_LASER, M_SETTLE, M_FLUSH, M_COUNT } measure_t;
typedef enum { P_OFF, P_LIST, P_RAW } pulse_mode_t;

static struct {
    config_t cfg;
    laser_t laser;
    pump_t pump;
    offset_t offset;
    sizing_t sizing;

    /* converter interrupt */
    detector_t det;
    capture_t cap;
    volatile bool relearn;
    volatile bool was_open; /* the cover, since the last start */
    volatile uint32_t blocks;
    pulse_t pulses[PULSE_RING];
    volatile uint32_t pulse_in, pulse_out, pulses_lost;
    raw_pulse_t raws[RAW_RING];
    volatile uint32_t raw_in, raw_out, raws_lost;
    volatile pulse_mode_t pulse_mode;
    uint16_t burst[BURST_LEN][2];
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
    uint32_t state_ms, fast_ms, slow_ms;
    laser_state_t shown_laser;
    uint32_t shown_stops;
    pump_fault_t shown_pump;
    bool fault;
    bool air_found;
    bme_cal_t air_cal;
    float flow, flow_temp, board_temp, air_pa, air_temp, air_rh, v5; /* air_temp, air_rh: outside the box */
    counts_t counts;
    uint64_t start_samples, start_busy;
    uint32_t start_lost;
    float flow_sum;
    uint32_t flow_n;
    uint32_t start_lines_lost;
    float zero_s;                /* length of the zero test, 0 if none runs */
    bool result_waiting;         /* in kept, until USB has room */
    uint32_t results_lost;
    bool cover_stored;           /* what flash says about must_see_open */
    bool cover_failed;
    uint32_t cover_ms;
    bool autostart;              /* still to do after this power-up */
    card_state_t shown_card;
    uint32_t card_ms;            /* of the last change */
    uint32_t card_lost;          /* results the card did not take */
    bool saved;
    uint32_t saved_ms;           /* when it took the last one */
    bool clock_ok;
    char later[4][COMMAND_MAX];  /* commands that came while the card was busy */
    int later_n;
} s;

static report_t rep, kept;

/* ---- settings ---- */

static laser_cfg_t laser_settings(void)
{
    laser_cfg_t l = {
        .limit_ma = s.cfg.laser_limit_ma,
        .stray_ref_na = s.cfg.stray_ref_na,
        .stray_ref_ma = s.cfg.stray_ref_ma,
        .monitor = (monitor_t)s.cfg.monitor,
        .monitor_n = (int)s.cfg.monitor_n,
        .hold_light = s.cfg.hold_light != 0,
    };
    memcpy(l.monitor_ma, s.cfg.monitor_ma, sizeof l.monitor_ma);
    memcpy(l.monitor_v, s.cfg.monitor_v, sizeof l.monitor_v);
    return l;
}

static void apply_config(void)
{
    detector_cfg_t c = {
        .threshold_sigma_x16 = (uint16_t)(s.cfg.threshold_sigma * 16),
        .threshold_min = (int32_t)(s.cfg.threshold_min_na * s.cfg.gain_ratio /
                                   LO_NA_PER_COUNT * DET_FIND_GAIN * FIND_LOSS),
        .hi_full = HI_FULL_COUNTS,
        .lo_full = LO_FULL_COUNTS,
        .width_min_x16 = 6 * 16,
        .width_max_x16 = 40 * 16,
        .length_max = 400,
    };
    laser_cfg_t l = laser_settings();
    uint32_t key = board_lock();
    s.det.cfg = c;
    s.laser.cfg = l;
    board_unlock(key);
    sizing_init(&s.sizing, (particles_t)s.cfg.particles, s.cfg.size_scale, s.cfg.gain_ratio);
}

void instrument_init(void)
{
    memset(&s, 0, sizeof s);
    config_load(&s.cfg, board_stored_config());
    detector_cfg_t none = {.threshold_sigma_x16 = 96, .length_max = 400};
    detector_init(&s.det, &none);
    capture_init(&s.cap);
    laser_cfg_t l = laser_settings();
    s.cover_stored = board_cover_needed();
    laser_init(&s.laser, &l, s.cover_stored);
    pump_init(&s.pump);
    offset_init(&s.offset);
    apply_config();
    s.burst_sent = -1;
    s.flow = s.flow_temp = s.board_temp = s.air_temp = s.air_rh = s.v5 = NAN;
    s.air_pa = NAN;
    uint8_t a[26], b[7];
    s.air_found = board_read_air_cal(a, b);
    if (s.air_found)
        bme_parse_cal(&s.air_cal, a, b);
    s.autostart = s.cfg.autostart && board_power_up();
    s.clock_ok = clock_now() != 0;
    card_init();
}

/* ---- interrupts ---- */

void instrument_samples(const uint16_t *hi, const uint16_t *lo)
{
    pulse_t found[32];
    const uint16_t *h, *l;
    if (s.relearn) {
        s.relearn = false;
        detector_relearn(&s.det);
    }
    capture_block(&s.cap, hi, lo, &h, &l);
    int n = detector_run(&s.det, h, l, CAPTURE_BLOCK, found, 32);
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
        uint16_t(*to)[2] = &s.burst[(BURST_BLOCKS - s.burst_blocks) * CAPTURE_BLOCK];
        for (int i = 0; i < CAPTURE_BLOCK; i++) {
            to[i][0] = hi[i];
            to[i][1] = lo[i];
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
    in->detector_na = detector_lo_level(&s.det) * LO_NA_PER_COUNT;
    in->jp1_fresh = s.jp1_fresh;
    in->jp1_v = s.jp1_v;
    laser_tick(&s.laser, in, out);
    if (s.laser.state == LASER_OFF && s.laser.open_ms >= COVER_OPEN_MS)
        s.was_open = true;
    if (!out->want_jp1)
        s.jp1_fresh = false;
    s.want_jp1 = out->want_jp1;
}

void instrument_cover_interrupt(void) { laser_cover_interrupt(&s.laser); }

/* ---- messages ---- */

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

/* To the computer, if there is one, and to the card */
static bool send_and_save(void)
{
    bool sent = report_send(&rep);
    if (!rep.full && card_queue(rep.text, rep.len + 2)) {
        s.saved = true;
        s.saved_ms = board_ms();
    } else if (!rep.full && card_state() == CARD_READY) {
        s.card_lost++;
    }
    return sent;
}

static void say(const char *type, const char *msg)
{
    report_begin(&rep, type);
    report_text(&rep, "message", msg);
    report_send(&rep);
}

static void event(const char *what, const char *msg)
{
    report_begin(&rep, "event");
    report_time();
    report_text(&rep, "what", what);
    report_text(&rep, "message", msg);
    send_and_save();
}

static void settings_report(void)
{
    report_begin(&rep, "settings");
    for (int i = 0; i < config_item_count; i++)
        report_num(&rep, config_items[i].name, (double)config_get(&s.cfg, &config_items[i]), 3);
    report_num(&rep, "laser_limit_ma", s.cfg.laser_limit_ma, 1);
    report_num(&rep, "laser_limit_mw", s.cfg.laser_limit_mw, 1);
    report_num(&rep, "stray_ref_na", s.cfg.stray_ref_na, 1);
    report_num(&rep, "stray_ref_ma", s.cfg.stray_ref_ma, 1);
    report_list(&rep, "monitor_ma", s.cfg.monitor_ma, (int)s.cfg.monitor_n, 1);
    report_list(&rep, "monitor_v", s.cfg.monitor_v, (int)s.cfg.monitor_n, 3);
}

/* NULL means it worked */
static void answer(const char *error)
{
    if (error)
        say("error", error);
    else
        say("ok", "");
}

/* Particles at the edge of the jet scatter 11% less light than average, and noise
 * takes off some more. So all are found only this far above the threshold. */
#define ALL_FOUND 1.3f

/* Height of a pulse that just reaches the threshold */
static float threshold_na(void)
{
    return (float)s.det.threshold_on * LO_NA_PER_COUNT / s.cfg.gain_ratio / DET_FIND_GAIN / FIND_LOSS;
}

static float noise_na(void) { return detector_noise(&s.det) * LO_NA_PER_COUNT / s.cfg.gain_ratio; }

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

static void stop_all(void)
{
    laser_stop(&s.laser);
    board_laser_kill();
    pump_stop(&s.pump);
    enter(M_IDLE);
}

static void abort_measuring(const char *why)
{
    stop_all();
    s.fault = true;
    event("measurement stopped", why);
}

static void begin_interval(void)
{
    uint32_t key = board_lock();
    s.start_samples = s.det.samples;
    s.start_busy = s.det.busy;
    s.start_lost = s.pulses_lost + s.det.lost;
    s.pulse_out = s.pulse_in;
    s.start_lines_lost = s.raws_lost;
    board_unlock(key);
    counts_clear(&s.counts);
    s.flow_sum = 0;
    s.flow_n = 0;
}

static void list_pulse(const pulse_t *p, const raw_pulse_t *raw)
{
    static char line[520];
    float na = sizing_na(&s.sizing, p);
    int n = snprintf(line, 100, "P,%.0f,%.2f,%.3f,%.1f,%u,", (double)p->start, (double)na,
                     (double)sizing_um(&s.sizing, na), p->width_x16 / 16.0, p->flags);
    if (raw) {
        /* hi and lo follow each other in the struct */
        _Static_assert(offsetof(raw_pulse_t, lo) ==
                           offsetof(raw_pulse_t, hi) + sizeof raw->hi, "gap");
        n += base64(line + n, (const uint8_t *)raw->hi, 4 * CAPTURE_LEN);
    }
    line[n++] = '\n';
    if (board_write_room() < n + KEEP_FREE || !board_write(line, n))
        s.raws_lost++;
}

/* Take pulses up to ring position end. */
static void drain_pulses(uint32_t end)
{
    while (s.pulse_out != end) {
        pulse_t p = s.pulses[s.pulse_out % PULSE_RING];
        s.pulse_out++;
        counts_add(&s.counts, &s.sizing, &p);
        if (s.pulse_mode == P_LIST)
            list_pulse(&p, NULL);
    }
}

static void card_warnings(void)
{
    card_state_t c = card_state();
    if (c == CARD_FAULT)
        report_word(&rep, "memory card stopped working: nothing is saved");
    if (c == CARD_FULL)
        report_word(&rep, "memory card full: nothing is saved");
    if (c == CARD_READY && s.card_lost)
        report_word(&rep, "memory card too slow: some results were not saved");
    if (c == CARD_READY && !s.clock_ok)
        report_word(&rep, "clock not set: send the time");
}

static void send_result(void)
{
    uint32_t key = board_lock();
    uint64_t samples = s.det.samples - s.start_samples;
    uint64_t busy = s.det.busy - s.start_busy;
    uint32_t end = s.pulse_in;
    uint32_t lost = s.pulses_lost + s.det.lost - s.start_lost;
    board_unlock(key);
    drain_pulses(end);

    const counts_t *c = &s.counts;
    float seconds = (float)samples / DET_SAMPLE_HZ;
    float flow = s.flow_n ? s.flow_sum / (float)s.flow_n : NAN;
    float volume = flow * seconds;
    float live = samples ? 1.0f - (float)busy / (float)samples : 0;
    float bins[BINS], counts[BINS];
    uint32_t total = c->above;
    for (int i = 0; i < BINS; i++) {
        counts[i] = (float)c->bin[i];
        bins[i] = concentration(c->bin[i], volume, live);
        total += c->bin[i];
    }
    if (s.result_waiting)
        s.results_lost++; /* the one before never got through: replace it */
    bool noisy = threshold_na() * ALL_FOUND > s.sizing.edge_na[0];
    bool flow_ok = fabsf(flow - s.cfg.flow_target) < 0.05f * s.cfg.flow_target;
    report_begin(&rep, s.zero_s > 0 ? "zero" : "result");
    report_time();
    report_num(&rep, "seconds", seconds, 2);
    if (s.zero_s > 0) {
        /* A counter that is blind or gets no air counts nothing either */
        float allowed = fmaxf(1, floorf(seconds / ZERO_ALLOWED_S + 0.01f));
        report_bool(&rep, "pass", (float)total <= allowed && flow_ok && !noisy && !lost);
        report_num(&rep, "false_counts", total, 0);
        report_num(&rep, "allowed_counts", allowed, 0);
    }
    report_num(&rep, "per_cm3", concentration(total, volume, live), 3);
    report_num(&rep, "per_cm3_error", concentration(1, volume, live) * sqrtf((float)total), 3);
    report_text(&rep, "size_table", s.sizing.table->name);
    report_list(&rep, "edges_um", bin_edges_um, BINS + 1, 2);
    report_list(&rep, "bins_per_cm3", bins, BINS, 3);
    report_list(&rep, "bin_counts", counts, BINS, 0);
    report_num(&rep, "below", c->below, 0);
    report_num(&rep, "above", c->above, 0);
    report_num(&rep, "spikes", c->spikes, 0);
    report_num(&rep, "too_long", c->too_long, 0);
    report_num(&rep, "flow_cm3_s", flow, 3);
    report_num(&rep, "volume_cm3", volume, 2);
    report_num(&rep, "live", live, 4);
    report_num(&rep, "air_c", s.air_temp, 1);
    report_num(&rep, "flow_c", s.flow_temp, 1);
    report_num(&rep, "board_c", s.board_temp, 1);
    report_num(&rep, "pressure_hpa", s.air_pa / 100, 1);
    report_num(&rep, "humidity", s.air_rh, 0);
    report_num(&rep, "laser_ma", s.laser.current_ma, 1);
    report_num(&rep, "laser_c", s.laser.temp_c, 1);
    report_num(&rep, "stray_na", s.laser.stray_na, 1);
    report_num(&rep, "trap_v", s.cfg.monitor == MONITOR_FITTED ? s.laser.monitor_v : NAN, 3);
    report_num(&rep, "light", s.laser.light, 3);
    report_num(&rep, "laser_trim_ma", s.laser.trim_ma, 2);
    report_num(&rep, "noise_na", noise_na(), 3);
    report_num(&rep, "smallest_um", sizing_um(&s.sizing, threshold_na()), 2);
    report_num(&rep, "width_us", c->width_n ? c->width_sum / c->width_n : NAN, 1);
    report_num(&rep, "gain_ratio", c->ratio_n >= 20 ? c->hi_sum / c->lo_sum : NAN, 2);
    report_num(&rep, "pump_v", s.pump.volts, 2);
    report_num(&rep, "supply_v", s.v5, 2);
    report_num(&rep, "results_lost", s.results_lost, 0);
    report_words(&rep, "warnings");
    if (!s.cfg.size_calibrated)
        report_word(&rep, "size not calibrated");
    if (!s.cfg.flow_calibrated)
        report_word(&rep, "flow not calibrated");
    if (!flow_ok)
        report_word(&rep, "flow off target");
    if (pump_high(&s.pump))
        report_word(&rep, "pump near full speed: filters are filling up");
    if (noisy)
        report_word(&rep, "too noisy: smallest particles are missed");
    if (c->spikes > 20 && c->spikes > total / 20)
        report_word(&rep, "many pulses rejected as too short: check laser flicker and electrical noise");
    if (live < 0.9f)
        report_word(&rep, "many overlapping particles");
    if (s.laser.hold == HOLD_AT_LIMIT)
        report_word(&rep, "laser light not steady: current at its limit");
    if (s.laser.hold == HOLD_ODD)
        report_word(&rep, "laser light far from its stored value: check trap and photodiode");
    if (s.cfg.monitor == MONITOR_FITTED && s.cfg.hold_light && s.laser.hold == HOLD_UNUSED)
        report_word(&rep, "laser light not held: no stored signal for this current");
    if (s.laser.stray_drifted)
        report_word(&rep, "stray light differs from setup");
    if (isnan(s.air_pa))
        report_word(&rep, "no pressure sensor: assumed 1013 hPa");
    if (isnan(s.air_temp))
        report_word(&rep, "no temperature and humidity: is the outside sensor plugged in?");
    if (s.air_rh > 75)
        report_word(&rep, "humid: particles are swollen");
    if (s.v5 < 4.5f)
        report_word(&rep, "supply voltage low");
    if (lost)
        report_word(&rep, "pulses lost");
    if (s.pulse_mode != P_OFF && s.raws_lost != s.start_lines_lost)
        report_word(&rep, "USB too slow: not every pulse was sent");
    card_warnings();
    report_words_end(&rep);
    s.result_waiting = !send_and_save() && board_write_room() >= 0;
    if (s.result_waiting)
        kept = rep;
}

static void poll_result(void)
{
    if (s.result_waiting && (board_write_room() < 0 || board_write(kept.text, kept.len + 2)))
        s.result_waiting = false;
}

static void start_counting(void)
{
    s.v5 = board_read_5v();
    begin_interval();
    enter(M_COUNT);
    event("counting", "");
    settings_report(); /* so that saved results explain themselves */
    send_and_save();
}

static void poll_measuring(void)
{
    uint32_t t = board_ms() - s.state_ms;
    if (s.measuring == M_IDLE)
        return;
    if (s.pump.state == PUMP_OFF) {
        abort_measuring(pump_fault_text(s.pump.fault));
        return;
    }
    if (s.measuring == M_PUMP && s.was_open) { /* closing it must not bring light */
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
    case M_PUMP:
        if (pump_steady(&s.pump)) {
            const char *e = laser_start(&s.laser, LASER_MODE_NORMAL, s.cfg.laser_ma);
            if (e)
                abort_measuring(e);
            else
                enter(M_LASER);
        } else if (t > FLOW_WAIT_MS) {
            abort_measuring("flow did not reach the target");
        }
        break;
    case M_LASER:
        if (s.laser.state == LASER_ON) {
            offset_init(&s.offset);
            enter(M_SETTLE);
        }
        break;
    case M_SETTLE:
        if (t > SETTLE_MIN_MS && s.offset.ready && !s.relearn && detector_ready(&s.det)) {
            if (s.zero_s > 0) {
                enter(M_FLUSH);
                event("flushing with filtered air", "");
            } else {
                start_counting();
            }
        } else if (t > SETTLE_MAX_MS) {
            abort_measuring("detector level did not settle");
        }
        break;
    case M_FLUSH:
        if (t > FLUSH_MS)
            start_counting();
        break;
    case M_COUNT: {
        uint32_t key = board_lock();
        uint64_t samples = s.det.samples - s.start_samples;
        board_unlock(key);
        float seconds = s.zero_s > 0 ? s.zero_s : s.cfg.interval_s;
        if ((double)samples >= (double)seconds * DET_SAMPLE_HZ) {
            send_result();
            if (s.zero_s > 0) {
                stop_all();
                break;
            }
            s.v5 = board_read_5v();
            begin_interval();
        }
        break;
    }
    }
}

/* ---- main loop ---- */

static void poll_sensors(uint32_t now)
{
    if (now - s.fast_ms < FAST_MS)
        return;
    float dt = (float)(now - s.fast_ms) / 1000.0f;
    s.fast_ms = now;

    uint8_t raw[9];
    float pa, tc;
    if (board_read_flow(raw) && sdp_parse(raw, &pa, &tc)) {
        s.flow_temp = tc;
        s.flow = flow_cm3_s(pa, tc, isnan(s.air_pa) ? 101325.0f : s.air_pa,
                            s.cfg.flow_r1, s.cfg.flow_r2);
        if (s.measuring == M_COUNT) {
            s.flow_sum += s.flow;
            s.flow_n++;
        }
    } else {
        s.flow = NAN;
    }
    if (s.pump.state == PUMP_STARTING)
        pump_supply(&s.pump, board_read_5v());
    pump_out_t po;
    pump_tick(&s.pump, s.flow, dt > 0.5f ? 0.5f : dt, &po);
    board_pump(po.enable, po.set_v);

    if (detector_ready(&s.det) && !s.relearn &&
        offset_tick(&s.offset, detector_hi_level(&s.det), detector_lo_level(&s.det), dt))
        s.relearn = true;
    board_base_set(s.offset.code);

    if (now - s.slow_ms >= 1000) {
        s.slow_ms = now;
        uint8_t air[8];
        float inside; /* the humidity in the warm box, of no use */
        if (!s.air_found || !board_read_air(air) || !bme_parse(&s.air_cal, air, &s.board_temp, &s.air_pa, &inside))
            s.board_temp = s.air_pa = NAN;
        if (!outside_read(&s.air_temp, &s.air_rh))
            s.air_temp = s.air_rh = NAN;
    }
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
        report_begin(&rep, "event");
        report_time();
        report_text(&rep, "what", now == LASER_ON ? "laser on" : "laser off");
        report_text(&rep, "message", now == LASER_ON ? "" : laser_reason_text(s.laser.reason));
        if (now == LASER_ON) {
            report_num(&rep, "laser_ma", s.laser.current_ma, 1);
            report_bool(&rep, "jp1_fitted", s.laser.jumper_on);
        } else {
            s.fault |= s.laser.reason > LASER_TIME_UP;
        }
        send_and_save();
    }
    s.shown_laser = now;
    s.shown_stops = stops;
    if (s.pump.fault != s.shown_pump) {
        s.shown_pump = s.pump.fault;
        if (s.pump.fault != PUMP_OK) {
            s.fault = true;
            event("pump off", pump_fault_text(s.pump.fault));
        }
    }
}

/* Keep must_see_open in flash. It is cleared only after that was stored. */
static void poll_cover(uint32_t now)
{
    if (!laser_is_off() || (s.cover_failed && now - s.cover_ms < COVER_RETRY_MS))
        return;
    bool needed = s.laser.must_see_open && !s.laser.seen_open;
    if (needed != s.cover_stored) {
        bool failed = !board_store_cover_needed(needed);
        if (failed) {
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
    char line[20 + 4 * (BURST_LINE * 4 / 3 + 1)];
    if (s.burst_sent < 0 || s.burst_blocks > 0)
        return;
    while (s.burst_sent < BURST_LEN) {
        int n = snprintf(line, 20, "B,%d,", s.burst_sent);
        n += base64(line + n, (const uint8_t *)s.burst[s.burst_sent], BURST_LINE * 4);
        line[n++] = '\n';
        if (board_write_room() < n + KEEP_FREE || !board_write(line, n))
            return; /* no room now, go on in the next round */
        s.burst_sent += BURST_LINE;
    }
    s.burst_sent = -1;
    event("burst done", "");
}

/* zero_s: length of a zero test, or 0 to measure until it is stopped */
static const char *start_measuring(float zero_s)
{
    if (s.measuring != M_IDLE)
        return "already measuring";
    if (!laser_is_off())
        return "laser is on: switch it off first";
    s.fault = false;
    s.was_open = false;
    s.zero_s = zero_s;
    s.shown_pump = s.pump.fault = PUMP_OK;
    pump_start(&s.pump, s.cfg.flow_target, s.cfg.pump_start_v, s.cfg.pump_normal_v);
    enter(M_PUMP);
    return NULL;
}

/* Without a command the laser may only start on an instrument that went
 * through its whole setup. */
static const char *autostart_ready(void)
{
    if (s.cfg.monitor != MONITOR_FITTED || !s.cfg.monitor_n)
        return "autostart needs the trap photodiode and its stored signal: laser monitor store";
    return NULL;
}

/* Once after a power-up, and never again after a stop */
static void poll_autostart(uint32_t now)
{
    if (!s.autostart || now < AUTOSTART_MS)
        return;
    s.autostart = false;
    if (s.measuring != M_IDLE)
        return;
    const char *e = autostart_ready();
    if (!e)
        e = start_measuring(0);
    s.fault |= e != NULL;
    event("autostart", e ? e : "");
}

static void poll_card(uint32_t now)
{
    card_poll();
    card_state_t c = card_state();
    if (c == s.shown_card)
        return;
    s.shown_card = c;
    s.card_ms = now;
    s.card_lost = 0;
    event("memory card", card_state_text(c));
    if (c == CARD_READY && s.measuring == M_COUNT) {
        settings_report();
        send_and_save();
    }
}

/* Without a computer the lights are all there is to see. So the yellow light
 * also tells that results are not kept, or not with their time. */
static bool not_saved(uint32_t now)
{
    card_state_t c = card_state();
    if (c == CARD_FAULT || c == CARD_FULL)
        return true;
    return s.cfg.autostart && ((c == CARD_NONE && now - s.card_ms > CARD_WAIT_MS) || !s.clock_ok);
}

/* Blue. Measuring: on, and off twice for a moment when a result went to the
 * card. Ready: a short blink every 3 s. Yellow. Warning: a blink every second.
 * Fault, it has stopped: four blinks a second. There is no red light on purpose:
 * laser glasses block it, and it could hide a laser leak. */
static void show_lights(uint32_t now)
{
    uint32_t saved = now - s.saved_ms;
    bool blue = s.measuring == M_COUNT ? !(s.saved && saved < 600 && saved / 150 % 2 == 0)
                                       : !s.fault && now % 3000 < 100;
    bool no_air = now > 5000 && (isnan(s.air_temp) || isnan(s.air_pa));
    bool yellow = s.fault ? now % 250 < 125 : (not_saved(now) || no_air) && now % 1000 < 500;
    board_leds(blue, yellow);
}

void instrument_drain(void)
{
    if (s.want_jp1 && !s.jp1_fresh) {
        s.jp1_v = board_read_jp1_v();
        s.jp1_fresh = true;
    }
    drain_pulses(s.pulse_in);
    while (s.raw_out != s.raw_in) {
        const raw_pulse_t *r = &s.raws[s.raw_out % RAW_RING];
        list_pulse(&r->pulse, r);
        s.raw_out++;
    }
}

void instrument_poll(void)
{
    uint32_t now = board_ms();
    poll_cover(now);
    poll_result();
    instrument_drain();
    poll_sensors(now);
    poll_measuring();
    poll_autostart(now);
    poll_events();
    poll_burst();
    poll_card(now);
    for (int i = 0; i < s.later_n; i++)
        instrument_command(s.later[i]);
    s.later_n = 0;
    show_lights(now);
}

/* ---- commands ---- */

static const char help[] =
    "# start | stop            pump, laser and counting\n"
    "# zero [MINUTES]          count false signals, with a particle filter on the inlet\n"
    "# status                  everything at a glance\n"
    "# laser on MA             laser alone, all checks (cover closed)\n"
    "# laser focus MA          30 s, 25 to 71 mA, JP1 off\n"
    "# laser test MA resistor  resistor in place of the laser, 10 minutes\n"
    "# laser off\n"
    "# laser limit MA [MW]     highest current, and the light power measured there\n"
    "# laser stray store|clear remember today's stray light as normal\n"
    "# laser monitor store|clear  same for the trap photodiode, at a few currents\n"
    "# pump on | pump off\n"
    "# pump store             remember today's pump voltage as normal\n"
    "# pulses off|list|raw     send every pulse, raw adds its samples\n"
    "# burst                   send 8192 samples in a row\n"
    "# time SECONDS            set the clock: seconds since 1970 (date +%s)\n"
    "# get | set NAME VALUE | save | defaults\n";

static void send_status(void)
{
    static const char *const names[] = {"idle", "starting pump", "starting laser",
                                        "settling", "flushing with filtered air", "counting"};
    report_begin(&rep, "status");
    report_text(&rep, "version", FIRMWARE_VERSION);
    report_time();
    report_text(&rep, "state", names[s.measuring]);
    report_bool(&rep, "zero_test", s.measuring != M_IDLE && s.zero_s > 0);
    report_text(&rep, "size_table", s.sizing.table->name);
    report_text(&rep, "laser", laser_state_text(s.laser.state));
    if (s.laser.state == LASER_OFF)
        report_text(&rep, "laser_reason", laser_reason_text(s.laser.reason));
    report_num(&rep, "laser_ma", s.laser.current_ma, 1);
    report_num(&rep, "laser_c", s.laser.temp_c, 1);
    report_num(&rep, "laser_limit_ma", s.cfg.laser_limit_ma, 0);
    if (s.laser.state == LASER_ON) {
        report_bool(&rep, "jp1_fitted", s.laser.jumper_on);
        report_num(&rep, "stray_na", s.laser.stray_na, 1);
        report_bool(&rep, "stray_drifted", s.laser.stray_drifted);
        report_num(&rep, "trap_v", s.cfg.monitor == MONITOR_FITTED ? s.laser.monitor_v : NAN, 3);
        report_num(&rep, "light", s.laser.light, 3);
        report_num(&rep, "laser_trim_ma", s.laser.trim_ma, 2);
        report_text(&rep, "light_hold", laser_hold_text(s.laser.hold));
    }
    report_num(&rep, "flow_cm3_s", s.flow, 3);
    report_num(&rep, "pump_v", s.pump.state == PUMP_OFF ? 0 : s.pump.volts, 2);
    report_num(&rep, "pump_normal_v", s.cfg.pump_normal_v > 0 ? s.cfg.pump_normal_v : NAN, 2);
    report_num(&rep, "pump_turned_v", s.pump.turned_v, 2);
    report_text(&rep, "pump_fault", pump_fault_text(s.pump.fault));
    report_num(&rep, "air_c", s.air_temp, 1);
    report_num(&rep, "flow_c", s.flow_temp, 1);
    report_num(&rep, "board_c", s.board_temp, 1);
    report_num(&rep, "pressure_hpa", s.air_pa / 100, 1);
    report_num(&rep, "humidity", s.air_rh, 0);
    report_text(&rep, "outside_sensor", isnan(s.air_temp) ? "not answering: is it plugged in?" : "ok");
    report_num(&rep, "supply_v", s.measuring == M_COUNT ? s.v5 : board_read_5v(), 2);
    report_num(&rep, "hi_level", detector_hi_level(&s.det), 0);
    report_num(&rep, "lo_level", detector_lo_level(&s.det), 0);
    report_num(&rep, "noise_na", noise_na(), 3);
    report_num(&rep, "smallest_um", sizing_um(&s.sizing, threshold_na()), 2);
    report_num(&rep, "pulse_lines_lost", s.raws_lost + s.cap.lost, 0);
    report_text(&rep, "card", card_state_text(card_state()));
    if (card_state() == CARD_READY)
        report_num(&rep, "card_file", card_file_number(), 0);
    report_send(&rep);
}

static const char not_number[] = "give plain numbers, such as: 130";

/* The whole word must be a number: "80mA" is not. */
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
    float ma = 0, mw = 0;
    s.fault = false;
    if (n == 3 && !strcmp(w[1], "on"))
        return number(w[2], &ma) ? laser_start(&s.laser, LASER_MODE_NORMAL, ma) : not_number;
    if (n == 3 && !strcmp(w[1], "focus"))
        return number(w[2], &ma) ? laser_start(&s.laser, LASER_MODE_FOCUS, ma) : not_number;
    if (n >= 3 && !strcmp(w[1], "test")) {
        if (n != 4 || strcmp(w[3], "resistor"))
            return "unplug the laser, fit the 10 ohm resistor, then: laser test MA resistor";
        return number(w[2], &ma) ? laser_start(&s.laser, LASER_MODE_TEST, ma) : not_number;
    }
    if (n == 3 && !strcmp(w[1], "stray")) {
        if (!strcmp(w[2], "clear")) {
            s.cfg.stray_ref_ma = s.cfg.stray_ref_na = 0;
        } else if (!strcmp(w[2], "store")) {
            if (s.laser.state != LASER_ON || s.laser.mode != LASER_MODE_NORMAL ||
                s.laser.t < 5000)
                return "needs: laser on, for 5 s or more";
            s.cfg.stray_ref_na = s.laser.slow_na;
            s.cfg.stray_ref_ma = s.laser.target_ma;
        } else {
            return "store or clear?";
        }
        apply_config();
        return NULL;
    }
    if (n == 3 && !strcmp(w[1], "monitor")) {
        if (!strcmp(w[2], "clear")) {
            if (!laser_is_off())
                return "laser is on: switch it off first";
            s.cfg.monitor_n = 0;
        } else if (!strcmp(w[2], "store")) {
            if (s.cfg.monitor != MONITOR_FITTED)
                return "first: set monitor 1";
            if (s.laser.state != LASER_ON || s.laser.mode != LASER_MODE_NORMAL ||
                s.laser.t < 1000)
                return "needs: laser on, for 1 s or more";
            if (s.laser.hold != HOLD_UNUSED)
                return "stored already, and used to hold the light: to start over, laser monitor clear";
            laser_cfg_t c = laser_settings();
            const char *e = laser_store_monitor(&c, s.laser.target_ma, s.laser.monitor_v);
            if (e)
                return e;
            s.cfg.monitor_n = (uint32_t)c.monitor_n;
            memcpy(s.cfg.monitor_ma, c.monitor_ma, sizeof c.monitor_ma);
            memcpy(s.cfg.monitor_v, c.monitor_v, sizeof c.monitor_v);
        } else {
            return "store or clear?";
        }
        apply_config();
        return NULL;
    }
    if ((n == 3 || n == 4) && !strcmp(w[1], "limit")) {
        if (!number(w[2], &ma) || (n == 4 && !number(w[3], &mw)))
            return not_number;
        if (!laser_is_off())
            return "laser is on: switch it off first";
        const char *e = laser_check_limit(ma, mw);
        if (e)
            return e;
        s.cfg.laser_limit_ma = ma;
        s.cfg.laser_limit_mw = mw;
        if (s.cfg.laser_ma > ma)
            s.cfg.laser_ma = ma;
        apply_config();
        return NULL;
    }
    return "try: help";
}

static const char *run(char **w, int n)
{
    if (!strcmp(w[0], "laser"))
        return laser_command(w, n);
    if (!strcmp(w[0], "start"))
        return start_measuring(0);
    if (!strcmp(w[0], "zero") && n <= 2) {
        float minutes = ZERO_MINUTES;
        if (n == 2 && !number(w[1], &minutes))
            return "give the minutes, such as: zero 10";
        if (!(minutes >= 1 && minutes <= ZERO_MOST_MINUTES))
            return "1 to 1440 minutes";
        return start_measuring(minutes * 60);
    }
    if (!strcmp(w[0], "stop")) {
        stop_all();
        s.fault = s.autostart = false;
        return NULL;
    }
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
    if (!strcmp(w[0], "pump") && n == 2 && !strcmp(w[1], "store")) {
        if (!pump_steady(&s.pump))
            return "the flow is not steady: send pump on and wait a little";
        s.cfg.pump_normal_v = s.pump.normal_v = s.pump.volts;
        return NULL;
    }
    if (!strcmp(w[0], "pump") && n == 2) {
        if (s.measuring != M_IDLE)
            return "measuring: stop first";
        if (!strcmp(w[1], "on")) {
            s.fault = false;
            s.shown_pump = s.pump.fault = PUMP_OK;
            pump_start(&s.pump, s.cfg.flow_target, s.cfg.pump_start_v, s.cfg.pump_normal_v);
        } else {
            pump_stop(&s.pump);
        }
        return NULL;
    }
    if (!strcmp(w[0], "pulses") && n == 2) {
        s.pulse_mode = !strcmp(w[1], "raw") ? P_RAW : !strcmp(w[1], "list") ? P_LIST : P_OFF;
        return NULL;
    }
    if (!strcmp(w[0], "burst")) {
        if (s.burst_sent >= 0)
            return "busy";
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
        if (!laser_is_off()) /* settings such as monitor change its checks */
            return "laser is on: switch it off first";
        const char *e = v > 0 && !strcmp(w[1], "autostart") ? autostart_ready() : NULL;
        if (!e)
            e = config_set(&s.cfg, it, v);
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

void instrument_command(char *line)
{
    char *w[5];
    int n = 0;
    for (char *t = strtok(line, " \t\r\n"); t && n < 5; t = strtok(NULL, " \t\r\n"))
        w[n++] = t;
    if (!n)
        return;
    poll_events(); /* a stop just before this command must still be told */
    if (!strcmp(w[0], "help")) {
        board_write(help, sizeof help - 1);
    } else if (!strcmp(w[0], "status")) {
        send_status();
    } else if (!strcmp(w[0], "get")) {
        settings_report();
        report_send(&rep);
    } else {
        answer(run(w, n));
    }
}

bool instrument_busy_room(void) { return s.later_n < (int)(sizeof s.later / sizeof *s.later); }

void instrument_busy_command(const char *line)
{
    char a[8] = "", b[8] = "";
    sscanf(line, "%7s %7s", a, b);
    if (!strcmp(a, "stop") || (!strcmp(a, "laser") && !strcmp(b, "off"))) {
        s.later_n = 0; /* what came before must not start the laser again */
        stop_all();
    }
    snprintf(s.later[s.later_n++], COMMAND_MAX, "%s", line);
}

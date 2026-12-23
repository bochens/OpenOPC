#include "instrument.h"
#include "board_api.h"
#include "config.h"
#include "fan.h"
#include "offset.h"
#include "pm.h"
#include "report.h"
#include "sizing.h"
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PULSE_RING 64u
#define RAW_RING 4u
#define BURST_BLOCKS 2
#define BURST_LEN (BURST_BLOCKS * CAPTURE_BLOCK)
#define BURST_LINE 64          /* samples per line of text */
#define FAST_MS 100u           /* fan, offset */
#define DEAD_MS 100u
#define COVER_RETRY_MS 1000u
/* Pulse and burst lines leave this much room in the queue, for one result. */
#define KEEP_FREE 1300
#define FAN_WAIT_MS 3000u
#define FAN_LOOK_MS 2000u      /* the fan must give a pulse within this */
#define SETTLE_MIN_MS 2000u
#define SETTLE_MAX_MS 20000u
/* The finding filter lowers a 19 us pulse to about 83% of its height. */
#define FIND_LOSS 0.83f
#define HI_FULL_COUNTS 3900
#define LO_FULL_COUNTS 3950
/* Only scatter signals this far above the threshold have a good length. */
#define CLEAR 6.0f
#define SPEED_LEAST 30u      /* enough for the air speed of one result */

typedef enum { M_IDLE, M_FAN, M_LASER, M_SETTLE, M_COUNT } measure_t;
typedef enum { P_OFF, P_LIST, P_RAW } pulse_mode_t;

static struct {
    config_t cfg;
    laser_t laser;
    fan_t fan;
    offset_t offset;
    sizing_t sizing;

    /* converter interrupt */
    detector_t det;
    capture_t cap;
    volatile bool relearn;
    volatile bool was_open; /* the lid, since the last start */
    volatile uint32_t blocks;
    pulse_t pulses[PULSE_RING];
    volatile uint32_t pulse_in, pulse_out, pulses_lost;
    raw_pulse_t raws[RAW_RING];
    volatile uint32_t raw_in, raw_out, raws_lost;
    volatile pulse_mode_t pulse_mode;
    int pulse_port, burst_port;
    uint16_t burst[BURST_LEN][2];
    volatile int burst_blocks;   /* still to fill */
    int burst_sent;              /* samples sent, -1 = no burst */

    /* timer interrupt */
    volatile uint32_t ms;
    uint32_t seen_blocks, seen_ms;
    volatile bool samples_alive;
    volatile float temp_c;

    /* main loop */
    measure_t measuring;
    uint32_t state_ms, fast_ms, slow_ms;
    laser_state_t shown_laser;
    uint32_t shown_stops;
    bool fan_on, fault;
    uint32_t fan_pulses, fan_ms;
    float v5;
    counts_t counts;
    mass_t mass;                 /* this result */
    hour_t hour;
    scatter_t scatter;           /* with a good length, this result */
    float light;                 /* share of the stored light, for the sizes */
    float small_na;              /* scatter signals below this show the air speed */
    uint64_t start_samples, start_busy;
    uint32_t start_lost, start_lines_lost, results_lost;
    bool cover_stored;           /* what flash says about must_see_open */
    bool cover_failed;
    uint32_t cover_ms;
} s;

static report_t rep;

/* ---- settings ---- */

static void set_scale(float light)
{
    s.light = light;
    sizing_init(&s.sizing, (particles_t)s.cfg.particles, s.cfg.size_scale * light,
                s.cfg.gain_ratio);
    s.small_na = s.sizing.scale * sizing_response_na((particles_t)s.cfg.particles, SPEED_TO_UM);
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
    uint32_t key = board_lock();
    s.det.cfg = c;
    s.laser.cfg = s.cfg.laser;
    board_unlock(key);
    set_scale(1);
}

static void fan_restart(void)
{
    fan_init(&s.fan, s.cfg.sheet_um, s.cfg.air_speed, s.cfg.fan_v);
}

void instrument_init(void)
{
    memset(&s, 0, sizeof s);
    config_load(&s.cfg, board_stored_config());
    detector_cfg_t none = {.threshold_sigma_x16 = 96, .length_max = 400};
    detector_init(&s.det, &none);
    capture_init(&s.cap);
    s.cover_stored = board_cover_needed();
    laser_init(&s.laser, &s.cfg.laser, s.cover_stored);
    offset_init(&s.offset);
    apply_config();
    fan_restart();
    s.burst_sent = -1;
    s.v5 = NAN;
    s.temp_c = board_read_temp();
    board_port(PORT_BOTH);
}

/* ---- interrupts ---- */

void instrument_samples(const uint16_t *hi, const uint16_t *lo)
{
    pulse_t found[24];
    const uint16_t *h, *l;
    if (s.relearn) {
        s.relearn = false;
        detector_relearn(&s.det);
    }
    capture_block(&s.cap, hi, lo, &h, &l);
    int n = detector_run(&s.det, h, l, CAPTURE_BLOCK, found, 24);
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
    in->temp_c = s.temp_c;
    laser_tick(&s.laser, in, out);
    if (s.laser.state == LASER_OFF && s.laser.lid_open)
        s.was_open = true;
}

void instrument_cover_interrupt(void) { laser_cover_interrupt(&s.laser); }

/* ---- messages ---- */

static void say(const char *type, const char *msg)
{
    report_begin(&rep, type);
    report_text(&rep, "message", msg);
    report_send(&rep);
}

/* To both ports, whoever asked last */
static void event(const char *what, const char *msg)
{
    board_port(PORT_BOTH);
    report_begin(&rep, "event");
    report_text(&rep, "what", what);
    report_text(&rep, "message", msg);
    report_send(&rep);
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

static void fan_run(bool on)
{
    if (on && !s.fan_on) {
        s.fan_pulses = board_fan_pulses();
        s.fan_ms = board_ms();
    }
    s.fan_on = on;
    board_fan(on, s.fan.volts);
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

static void begin_interval(void)
{
    /* Less light than stored makes every pulse smaller. */
    float light = s.laser.light;
    set_scale(light > 0.4f && light < 1.3f ? light : 1);
    uint32_t key = board_lock();
    s.start_samples = s.det.samples;
    s.start_busy = s.det.busy;
    s.start_lost = s.pulses_lost + s.det.lost;
    s.pulse_out = s.pulse_in;
    s.start_lines_lost = s.raws_lost + s.cap.lost;
    board_unlock(key);
    counts_clear(&s.counts);
    s.mass = (mass_t){0};
    s.scatter = (scatter_t){0};
}

/* Returns false if there is no room now. */
static bool list_pulse(const pulse_t *p, const raw_pulse_t *raw)
{
    static char line[460];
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
    board_port(PORT_BOTH);
    return sent || room < 0; /* nobody listens: forget it */
}

/* PM1, PM2.5 and PM10 in ug/m3. unseen_mass stands for particles that are too
 * small to see: they come with the smallest ones that are seen. */
static void report_mass(const mass_t *m, const char *const name[4])
{
    float unseen = s.cfg.unseen_mass * m->pm1;
    report_num(&rep, name[0], (m->pm1 + unseen) / m->cm3, 1);
    report_num(&rep, name[1], (m->pm2_5 + unseen) / m->cm3, 1);
    report_num(&rep, name[2], (m->pm10 + unseen) / m->cm3, 1);
    report_num(&rep, name[3], mass_error(m), 1);
}

/* Take pulses up to ring position end. */
static void drain_pulses(uint32_t end)
{
    while (s.pulse_out != end) {
        pulse_t p = s.pulses[s.pulse_out % PULSE_RING];
        s.pulse_out++;
        counts_add(&s.counts, &s.sizing, &p);
        float na = sizing_na(&s.sizing, &p);
        if (!(p.flags & (PULSE_TOO_LONG | PULSE_TOO_SHORT)))
            pm_add(&s.mass, sizing_um(&s.sizing, na), s.cfg.density);
        if (!(p.flags & (PULSE_TOO_LARGE | PULSE_TOO_SHORT)) && na < s.small_na &&
            na > CLEAR * threshold_na()) {
            scatter_add(&s.fan.scatter, p.width_x16 / 16.0f);
            scatter_add(&s.scatter, p.width_x16 / 16.0f);
        }
        if (s.pulse_mode == P_LIST)
            s.raws_lost += !list_pulse(&p, NULL);
    }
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
    float width = scatter_width(&s.scatter);
    float speed = scatter_count(&s.scatter) >= SPEED_LEAST ? fan_speed(s.cfg.sheet_um, width) : NAN;
    if (isnan(speed))
        speed = s.fan.speed;
    bool guessed = isnan(speed);
    float volume = (guessed ? s.cfg.air_speed : speed) * JET_MM2 * seconds;
    float live = samples ? 1.0f - (float)busy / (float)samples : 0;
    float bins[BINS], counts[BINS];
    uint32_t total = c->above;
    for (int i = 0; i < BINS; i++) {
        counts[i] = (float)c->bin[i];
        bins[i] = concentration(c->bin[i], volume, live);
        total += c->bin[i];
    }
    board_port(PORT_BOTH);
    report_begin(&rep, "result");
    report_num(&rep, "time_s", s.ms / 1000.0, 1);
    report_num(&rep, "seconds", seconds, 2);
    report_num(&rep, "per_cm3", concentration(total, volume, live), 3);
    report_num(&rep, "per_cm3_error", concentration(1, volume, live) * sqrtf((float)total), 3);
    static const char *const now[] = {"pm1", "pm2_5", "pm10", "pm10_error"};
    static const char *const hour[] = {"pm1_hour", "pm2_5_hour", "pm10_hour", "pm10_hour_error"};
    mass_t sum;
    s.mass.cm3 = volume * live;
    hour_add(&s.hour, &s.mass, seconds);
    report_mass(&s.mass, now);
    float hour_s = hour_sum(&s.hour, &sum);
    report_mass(&sum, hour);
    report_num(&rep, "hour_minutes", hour_s / 60, 1);
    report_num(&rep, "density", s.cfg.density, 2);
    report_text(&rep, "size_table", s.sizing.table->name);
    report_list(&rep, "edges_um", bin_edges_um, BINS + 1, 2);
    report_list(&rep, "bins_per_cm3", bins, BINS, 3);
    report_list(&rep, "bin_counts", counts, BINS, 0);
    report_num(&rep, "below", c->below, 0);
    report_num(&rep, "above", c->above, 0);
    report_num(&rep, "spikes", c->spikes, 0);
    report_num(&rep, "too_long", c->too_long, 0);
    report_num(&rep, "air_speed", speed, 3);
    report_num(&rep, "volume_cm3", volume, 3);
    report_num(&rep, "live", live, 4);
    report_num(&rep, "light", s.laser.light, 3);
    report_num(&rep, "laser_ma", s.laser.current_ma, 2);
    report_num(&rep, "module_c", s.temp_c, 0);
    report_num(&rep, "stray_na", s.laser.stray_na, 1);
    report_num(&rep, "noise_na", noise_na(), 4);
    report_num(&rep, "smallest_um", sizing_um(&s.sizing, threshold_na()), 2);
    report_num(&rep, "width_us", width, 1);
    report_num(&rep, "gain_ratio", c->ratio_n >= 20 ? c->hi_sum / c->lo_sum : NAN, 2);
    report_num(&rep, "fan_v", s.fan.volts, 2);
    report_num(&rep, "supply_v", s.v5, 2);
    report_num(&rep, "results_lost", s.results_lost, 0);
    report_words(&rep, "warnings");
    if (!s.cfg.size_calibrated)
        report_word(&rep, "size not calibrated");
    if (!s.cfg.flow_calibrated)
        report_word(&rep, "flow not calibrated");
    if (guessed)
        report_word(&rep, "air speed not known yet: too few particles");
    else if (fan_weak(&s.fan))
        report_word(&rep, "air too slow at full fan speed: is the inlet blocked?");
    else if (!(fabsf(speed - s.cfg.air_speed) < 0.1f * s.cfg.air_speed))
        report_word(&rep, "air speed off target");
    if (threshold_na() * ALL_FOUND > s.sizing.edge_na[0])
        report_word(&rep, "too noisy: smallest particles are missed");
    if (c->spikes > 20 && c->spikes > total / 20)
        report_word(&rep, "many pulses rejected as too short");
    if (live < 0.9f)
        report_word(&rep, "many overlapping particles");
    if (s.laser.hold == HOLD_AT_LIMIT)
        report_word(&rep, "less laser light: too warm, or the laser is ageing. Sizes are corrected for it");
    if (s.laser.stray_drifted)
        report_word(&rep, "stray light differs from setup");
    if (s.v5 < 4.6f)
        report_word(&rep, "supply voltage low");
    if (lost)
        report_word(&rep, "pulses lost");
    if (s.pulse_mode != P_OFF && s.raws_lost + s.cap.lost != s.start_lines_lost)
        report_word(&rep, "not every pulse was sent");
    report_words_end(&rep);
    if (!report_send(&rep) && board_write_room() >= 0)
        s.results_lost++;
}

static void poll_measuring(void)
{
    uint32_t t = board_ms() - s.state_ms;
    if (s.measuring == M_IDLE)
        return;
    if (s.measuring == M_FAN && s.was_open) { /* closing it must not bring light */
        abort_measuring("the lid is open, or was opened");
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
            offset_init(&s.offset);
            enter(M_SETTLE);
        }
        break;
    case M_SETTLE:
        if (t > SETTLE_MIN_MS && s.offset.ready && !s.relearn && detector_ready(&s.det)) {
            s.v5 = board_read_5v();
            begin_interval();
            hour_clear(&s.hour);
            enter(M_COUNT);
            event("counting", "");
        } else if (t > SETTLE_MAX_MS) {
            abort_measuring("detector level did not settle");
        }
        break;
    case M_COUNT: {
        uint32_t key = board_lock();
        uint64_t samples = s.det.samples - s.start_samples;
        board_unlock(key);
        if ((double)samples >= (double)s.cfg.interval_s * DET_SAMPLE_HZ) {
            send_result();
            s.v5 = board_read_5v();
            begin_interval();
        }
        break;
    }
    }
}

/* ---- main loop ---- */

static void poll_fan(uint32_t now, float dt)
{
    if (!s.fan_on)
        return;
    if (s.measuring == M_COUNT)
        fan_tick(&s.fan, dt);
    board_fan(true, s.fan.volts);
    if (now - s.fan_ms < FAN_LOOK_MS)
        return;
    uint32_t pulses = board_fan_pulses();
    bool turns = pulses != s.fan_pulses;
    s.fan_pulses = pulses;
    s.fan_ms = now;
    if (turns)
        return;
    if (s.measuring != M_IDLE) {
        abort_measuring("fan does not turn");
    } else {
        fan_run(false);
        s.fault = true;
        event("fan off", "fan does not turn");
    }
}

static void poll_slow(uint32_t now)
{
    if (now - s.fast_ms < FAST_MS)
        return;
    float dt = (float)(now - s.fast_ms) / 1000.0f;
    s.fast_ms = now;
    poll_fan(now, dt > 0.5f ? 0.5f : dt);
    if (detector_ready(&s.det) && !s.relearn &&
        offset_tick(&s.offset, detector_hi_level(&s.det), detector_lo_level(&s.det), dt))
        s.relearn = true;
    board_base_set(s.offset.code);
    if (now - s.slow_ms >= 1000) {
        s.slow_ms = now;
        s.temp_c = board_read_temp();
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

/* Keep must_see_open in flash. The laser may start only once it is there. */
static void poll_cover(uint32_t now)
{
    bool needed = s.laser.must_see_open;
    s.laser.lid_unsaved = needed != s.cover_stored;
    if (needed == s.cover_stored || !laser_is_off() ||
        (s.cover_failed && now - s.cover_ms < COVER_RETRY_MS))
        return;
    if (board_store_cover_needed(needed)) {
        s.cover_failed = false;
        s.cover_stored = needed;
        s.laser.lid_unsaved = false;
        return;
    }
    if (!s.cover_failed)
        event("memory fault", "could not store the state of the lid switches");
    s.cover_failed = true;
    s.cover_ms = now;
}

static void poll_burst(void)
{
    char line[20 + 4 * (BURST_LINE * 4 / 3 + 1)];
    if (s.burst_sent < 0 || s.burst_blocks > 0)
        return;
    board_port(s.burst_port);
    while (s.burst_sent < BURST_LEN) {
        int n = snprintf(line, 20, "B,%d,", s.burst_sent);
        n += base64(line + n, (const uint8_t *)s.burst[s.burst_sent], BURST_LINE * 4);
        line[n++] = '\n';
        if (board_write_room() < n + KEEP_FREE || !board_write(line, n)) {
            board_port(PORT_BOTH);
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
    board_port(PORT_BOTH);
    poll_cover(now);
    drain_pulses(s.pulse_in);
    while (s.raw_out != s.raw_in) {
        const raw_pulse_t *r = &s.raws[s.raw_out % RAW_RING];
        if (!list_pulse(&r->pulse, r))
            break; /* wait. If it lasts, s.cap.lost counts the ones missed */
        s.raw_out++;
    }
    poll_slow(now);
    poll_measuring();
    poll_events();
    poll_burst();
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
    "# laser focus             8 mA for the focus gauge, 10 minutes\n"
    "# laser test MA resistor  100 ohm in place of the laser, 10 minutes\n"
    "# fan on | off\n"
    "# pulses off|list|raw     send every pulse, raw adds its samples\n"
    "# burst                   send 1024 samples in a row\n"
    "# get | set NAME VALUE | save | defaults\n";

static void send_status(void)
{
    static const char *const names[] = {"idle", "starting fan", "starting laser",
                                        "settling", "counting"};
    const laser_t *l = &s.laser;
    report_begin(&rep, "status");
    report_text(&rep, "version", FIRMWARE_VERSION);
    report_text(&rep, "state", names[s.measuring]);
    report_text(&rep, "size_table", s.sizing.table->name);
    report_text(&rep, "laser", laser_state_text(l->state));
    if (l->state == LASER_OFF) {
        report_text(&rep, "laser_reason", laser_reason_text(l->reason));
        report_bool(&rep, "lid_open", l->lid_open);
        report_bool(&rep, "open_lid_once", l->must_see_open);
    }
    report_num(&rep, "laser_ma", l->current_ma, 2);
    report_num(&rep, "laser_limit_ma", s.cfg.laser.ref_ma > 0 && l->mode == LASER_MODE_NORMAL
                                           ? laser_limit_at_ma(&s.cfg.laser, s.temp_c)
                                           : laser_limit_ma(&s.cfg.laser), 1);
    report_num(&rep, "laser_threshold_ma", l->threshold_ma, 2);
    if (l->state == LASER_ON) {
        report_num(&rep, "monitor_v", l->monitor_v, 3);
        report_num(&rep, "light", l->light, 3);
        report_text(&rep, "light_hold", laser_hold_text(l->hold));
        report_num(&rep, "stray_na", l->stray_na, 1);
        report_bool(&rep, "stray_drifted", l->stray_drifted);
    }
    report_num(&rep, "module_c", s.temp_c, 0);
    report_num(&rep, "air_speed", s.fan.speed, 3);
    report_num(&rep, "fan_v", s.fan_on ? s.fan.volts : 0, 2);
    report_num(&rep, "supply_v", s.measuring == M_COUNT ? s.v5 : board_read_5v(), 2);
    report_num(&rep, "hi_level", detector_hi_level(&s.det), 0);
    report_num(&rep, "lo_level", detector_lo_level(&s.det), 0);
    report_num(&rep, "noise_na", noise_na(), 4);
    report_num(&rep, "smallest_um", sizing_um(&s.sizing, threshold_na()), 2);
    report_num(&rep, "pulse_lines_lost", s.raws_lost + s.cap.lost, 0);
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
    if (n == 2 && !strcmp(w[1], "focus"))
        return laser_start(&s.laser, LASER_MODE_FOCUS, 0);
    if (n == 3 && !strcmp(w[1], "setup"))
        return number(w[2], &ma) ? laser_start(&s.laser, LASER_MODE_SETUP, ma) : not_number;
    if (n >= 3 && !strcmp(w[1], "test")) {
        if (n != 4 || strcmp(w[3], "resistor"))
            return "no laser fitted, 100 ohm between pads 2 and 3 of J3, then: laser test MA resistor";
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

static const char *run(char **w, int n, int port)
{
    if (!strcmp(w[0], "laser"))
        return laser_command(w, n);
    if (!strcmp(w[0], "start")) {
        if (s.measuring != M_IDLE)
            return "already measuring";
        if (!laser_is_off())
            return "laser is on: switch it off first";
        if (!(s.cfg.laser.ref_ma > 0))
            return "no light stored yet: see laser setup";
        s.fault = false;
        s.was_open = false;
        fan_restart();
        fan_run(true);
        enter(M_FAN);
        return NULL;
    }
    if (!strcmp(w[0], "stop")) {
        stop_all();
        s.fault = false;
        return NULL;
    }
    if (!strcmp(w[0], "fan") && n == 2) {
        if (s.measuring != M_IDLE)
            return "measuring: stop first";
        fan_restart();
        fan_run(!strcmp(w[1], "on"));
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
        if (!laser_is_off()) /* laser_ohm changes its checks */
            return "laser is on: switch it off first";
        const char *e = config_set(&s.cfg, it, v);
        if (!e) {
            apply_config();
            fan_restart();
        }
        return e;
    }
    if (!strcmp(w[0], "save") || !strcmp(w[0], "defaults")) {
        /* Writing flash holds up the processor for some 25 ms. */
        if (!laser_is_off() || s.measuring != M_IDLE)
            return "stop first";
        if (w[0][0] == 'd') {
            config_defaults(&s.cfg);
            apply_config();
            fan_restart();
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
        report_num(&rep, "stored_module_c", s.cfg.laser.ref_c, 0);
        report_num(&rep, "stored_monitor_v", s.cfg.laser.light_v, 3);
        report_num(&rep, "stored_slope", s.cfg.laser.slope, 4);
        report_num(&rep, "stored_stray_na", s.cfg.laser.stray_na, 1);
        report_send(&rep);
    } else {
        const char *e = run(w, n, port);
        board_port(port); /* run may have sent an event */
        say(e ? "error" : "ok", e ? e : "");
    }
    board_port(PORT_BOTH);
}

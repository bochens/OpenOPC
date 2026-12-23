#include "control.h"
#include "air.h"
#include "bias.h"
#include "clock.h"
#include "control_board.h"
#include "link.h"
#include "report.h"
#include "sensors.h"
#include "settings.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define FAST_MS 100u
#define AIR_WAIT_MS 40000u
#define SETTLE_MS 3000u
#define SENSORS_LATE_MS 50u       /* they come every 10 ms */
#define COUNTER_BOOT_MS 5000u     /* it needs this long to answer after a reset */
#define COUNTER_BOOT_MAX_MS 80000u
#define RESET_MS 20u
#define KEEP_RETRY_MS 1000u
#define AUTOSTART_MS 5000u
#define INPUT_LOW_V 10.5f         /* as in lasers.c */
#define INPUT_BACK_V 11.0f

typedef enum { M_IDLE, M_AIR, M_LASERS, M_SETTLE, M_COUNT } measure_t;

static struct {
    settings_t cfg;
    lasers_t lasers;
    pump_t pump;
    bias_t bias;
    link_t link;

    /* timer interrupt */
    volatile uint32_t ms;
    volatile float stray;
    volatile uint32_t sensors_ms;  /* when the last packet with new samples came */
    volatile bool sensors_seen, trig_ok;

    /* main loop */
    measure_t measuring;
    uint32_t state_ms, fast_ms, slow_ms, keep_ms;
    lasers_state_t shown_state;
    uint32_t shown_stops;
    pump_fault_t shown_pump;
    keep_t kept;
    bool keep_failed, fault, input_low, close_due;
    enum { STORE_NO, STORE_ASK, STORE_WAIT } storing;
    uint32_t samples;              /* of the last packet */
    uint32_t boot_ms, boot_wait;
    bool in_reset;
    bool autostart;                /* still to do after this power-up */
    uint32_t born_ms;
    float pressure_drop, speed, sample_flow, flow_temp, nozzle_temp;
    float air_temp, air_pa, air_rh;
    float far_s;                   /* the speed has been off by more than 10% */
    bool weather_found;
    bme_cal_t weather_cal;
    supplies_t v;
} s;

static report_t rep;

/* Every line for the host goes through the link. report.c calls this. */
bool board_write(const char *text, int len)
{
    static uint8_t packet[LINK_MAX + LINK_EXTRA];
    int n = link_pack(packet, LINK_LINE, text, len);
    return n && board_send(packet, n);
}

static void answer(const char *error)
{
    report_begin(&rep, error ? "error" : "ok");
    report_text(&rep, "message", error ? error : "");
    report_send(&rep);
}

static void event(const char *what, const char *message)
{
    report_begin(&rep, "event");
    report_text(&rep, "what", what);
    report_text(&rep, "message", message);
    report_send(&rep);
}

static void apply(void)
{
    uint32_t key = board_lock();
    s.lasers.cfg = s.cfg.lasers;
    board_unlock(key);
}

/* The enable line is low. During the test of the cut-off it is high. */
static bool really_off(void) { return s.lasers.state == LASERS_OFF && !s.lasers.start_request; }
static bool lasers_off(void) { return s.lasers.state <= LASERS_CUT_TEST && !s.lasers.start_request; }

void control_init(void)
{
    memset(&s, 0, sizeof s);
    bool loaded = settings_load(&s.cfg, board_stored_settings());
    s.kept = board_kept();
    lasers_init(&s.lasers, &s.cfg.lasers, s.kept.must_see_open, (lasers_why_t)s.kept.locked);
    pump_init(&s.pump);
    bias_stop(&s.bias);
    s.speed = s.sample_flow = s.flow_temp = s.nozzle_temp = s.pressure_drop = NAN;
    s.air_temp = s.air_pa = s.air_rh = NAN;
    s.stray = NAN;
    uint8_t a[26], b[7];
    s.weather_found = board_read_air_cal(a, b);
    if (s.weather_found)
        bme_parse_cal(&s.weather_cal, a, b);
    s.autostart = s.cfg.autostart > 0 && board_power_up();
    s.born_ms = s.boot_ms = board_ms();
    s.boot_wait = COUNTER_BOOT_MS;
    s.v = board_supplies();
    if (!loaded)
        event("settings", "none stored, using the defaults");
}

/* ---- timer interrupt ---- */

void control_ms(lasers_in_t *in, lasers_out_t *out)
{
    s.ms++;
    in->samples_alive = s.sensors_seen && s.ms - s.sensors_ms < SENSORS_LATE_MS;
    in->stray = in->samples_alive ? s.stray : NAN;
    lasers_tick(&s.lasers, in, out);
    board_trig(out->steady && s.trig_ok);
}

void control_cover_interrupt(void)
{
    board_trig(false);
    lasers_cover_interrupt(&s.lasers);
}

/* ---- measuring ---- */

static void enter(measure_t m) { s.measuring = m; s.state_ms = board_ms(); s.trig_ok = false; }

static void stop_all(void)
{
    enter(M_IDLE);
    board_trig(false);
    lasers_stop(&s.lasers);
    pump_stop(&s.pump);
    bias_stop(&s.bias);
}

static void abort_measuring(const char *why)
{
    stop_all();
    s.fault = true;
    event("stopped", why);
}

static const char *start_measuring(void)
{
    if (s.measuring != M_IDLE)
        return "already measuring";
    if (!lasers_off())
        return "lasers are on: switch them off first";
    if (s.lasers.locked)
        return "locked by a fault: repair the board, then send: laser unlock";
    if (s.input_low || !(s.v.input_v >= INPUT_BACK_V))
        return "supply voltage low";
    s.fault = false;
    s.shown_pump = s.pump.fault = PUMP_OK;
    s.bias.fault = false;
    bias_start(&s.bias);
    pump_start(&s.pump, s.cfg.speed, s.cfg.pump_start_v);
    enter(M_AIR);
    return NULL;
}

/* Without a command the lasers may only start on an instrument that went
 * through its whole setup. */
static const char *autostart_ready(void)
{
    for (int k = 0; k < LASERS; k++)
        if (s.cfg.laser_ma[k] > 0 && !s.cfg.lasers.points[k])
            return "autostart needs the stored light of every laser in use: laser store";
    return s.cfg.lasers.stray > 0 ? NULL : "autostart needs the stored stray light: laser stray store";
}

/* Once after a power-up, and never again after a stop */
static void poll_autostart(uint32_t now)
{
    if (!s.autostart || now - s.born_ms < AUTOSTART_MS)
        return;
    s.autostart = false;
    if (s.measuring != M_IDLE || !lasers_off())
        return;
    const char *e = autostart_ready();
    if (!e)
        e = start_measuring();
    s.fault |= e != NULL;
    event("autostart", e ? e : "");
}

static void poll_measuring(uint32_t now)
{
    uint32_t t = now - s.state_ms;
    if (s.measuring == M_IDLE)
        return;
    if (s.pump.state == PUMP_OFF) {
        abort_measuring(pump_fault_text(s.pump.fault));
        return;
    }
    if (s.bias.state == BIAS_OFF) {
        abort_measuring("the violet sensor's supply isn't at the voltage asked for");
        return;
    }
    if (s.measuring >= M_LASERS && lasers_off()) {
        abort_measuring(lasers_why_text(s.lasers.why));
        return;
    }
    switch (s.measuring) {
    case M_IDLE:
        break;
    case M_AIR:
        if (pump_steady(&s.pump) && bias_steady(&s.bias)) {
            const char *e = lasers_start(&s.lasers, LASERS_NORMAL, s.cfg.laser_ma);
            if (e)
                abort_measuring(e);
            else
                enter(M_LASERS);
        } else if (t > AIR_WAIT_MS) {
            abort_measuring("the air speed did not settle");
        }
        break;
    case M_LASERS:
        if (s.lasers.state == LASERS_ON && !lasers_read_trap(&s.lasers)) /* so that the light of each is known */
            enter(M_SETTLE);
        break;
    case M_SETTLE:
        if (t > SETTLE_MS && s.lasers.store_done) {
            enter(M_COUNT);
            event("counting", "");
        }
        break;
    case M_COUNT:
        s.trig_ok = bias_steady(&s.bias);
        break;
    }
}

/* ---- air, supplies ---- */

static float inside_temp(void) { return isnan(s.air_temp) ? s.nozzle_temp : s.air_temp; }

static void read_air(float dt)
{
    uint8_t raw[9];
    float pa, t, h;
    float air_pa = isnan(s.air_pa) ? 101325.0f : s.air_pa, air_c = isnan(inside_temp()) ? 25 : inside_temp();
    if (board_read_nozzle(raw) && nozzle_parse(raw, &pa, &t)) {
        s.pressure_drop = pa;
        s.nozzle_temp = t;
        s.speed = nozzle_speed(pa, air_density(air_pa, air_c, isnan(s.air_rh) ? 40 : s.air_rh), s.cfg.speed_factor);
    } else {
        s.pressure_drop = s.nozzle_temp = s.speed = NAN;
    }
    if (board_read_flow(raw) && sdp_parse(raw, &pa, &t)) {
        s.flow_temp = t;
        s.sample_flow = flow_cm3_s(pa, t, air_pa, 1 / s.cfg.flow_scale, 0);
    } else {
        s.flow_temp = s.sample_flow = NAN;
    }
    bool far = !(fabsf(s.speed - s.cfg.speed) <= 0.1f * s.cfg.speed);
    s.far_s = far && s.pump.state == PUMP_RUNNING ? s.far_s + dt : 0;
    if (s.ms - s.slow_ms >= 1000 || !s.slow_ms) {
        s.slow_ms = s.ms;
        if (s.weather_found && board_read_air(raw) && bme_parse(&s.weather_cal, raw, &t, &pa, &h)) {
            s.air_temp = t;
            s.air_pa = pa;
            s.air_rh = h;
        } else {
            s.air_temp = s.air_pa = s.air_rh = NAN;
        }
    }
}

/* The lasers are off already: lasers.c looks every ms and waits shorter. */
static void watch_input(void)
{
    if (!s.input_low && !(s.v.input_v >= INPUT_LOW_V)) {
        s.input_low = true;
        if (s.measuring != M_IDLE)
            abort_measuring("supply voltage low");
        else
            stop_all();
        s.close_due = true;
    } else if (s.input_low && s.v.input_v >= INPUT_BACK_V) {
        s.input_low = false; /* and wait for a command */
    }
}

/* Lasers first, then the pump, then the file on the card. */
static void poll_close(void)
{
    static uint8_t packet[LINK_EXTRA];
    if (s.close_due && really_off() && board_send(packet, link_pack(packet, LINK_CLOSE, NULL, 0)))
        s.close_due = false;
}

static void watch_heat(void)
{
    if (!(inside_temp() > PUMP_HOTTEST_C) || s.pump.state == PUMP_OFF)
        return;
    if (s.measuring != M_IDLE)
        abort_measuring("too hot inside: above 50 C the pump must not run");
    else {
        pump_stop(&s.pump);
        event("pump off", "too hot inside: above 50 C the pump must not run");
    }
}

static uint32_t flags(uint32_t now_unix)
{
    uint32_t f = 0;
    if (!(fabsf(s.speed - s.cfg.speed) <= 0.03f * s.cfg.speed))
        f |= AIR_SPEED_OFF;
    if (s.far_s > 1)
        f |= AIR_SPEED_FAR;
    if (isnan(s.speed))
        f |= AIR_NO_PRESSURE;
    if (isnan(s.sample_flow))
        f |= AIR_NO_FLOW;
    if (isnan(s.air_temp))
        f |= AIR_NO_WEATHER;
    if (pump_high(&s.pump))
        f |= AIR_PUMP_HIGH;
    for (int k = 0; k < LASERS; k++) {
        if (s.lasers.light_odd[k])
            f |= AIR_LIGHT_ODD;
        else if (s.lasers.target_ma[k] > 0 && isnan(s.lasers.light[k]))
            f |= AIR_LIGHT_UNKNOWN;
    }
    if (!bias_steady(&s.bias))
        f |= AIR_VIOLET_OFF;
    if (!(s.cfg.calibrated > 0))
        f |= AIR_NOT_CALIBRATED;
    if (!now_unix)
        f |= AIR_CLOCK_UNSET;
    return f;
}

static void send_air(void)
{
    static uint8_t packet[sizeof(link_air_t) + LINK_EXTRA];
    link_air_t a = {
        .version = LINK_VERSION,
        .unix_s = clock_now(),
        .measuring = s.measuring == M_COUNT,
        .speed = s.speed / s.cfg.speed,
        .sample_cm3_s = s.sample_flow,
        .temp_c = s.air_temp,
        .pressure_pa = s.air_pa,
        .humidity = s.air_rh,
        .violet_v = s.v.bias_v,
        .interval_s = s.cfg.interval_s,
        .raw = s.cfg.raw,
        .density = s.cfg.density,
    };
    a.flags = flags(a.unix_s);
    for (int k = 0; k < LASERS; k++) {
        a.laser_ma[k] = s.lasers.current_ma[k];
        a.light[k] = s.lasers.light[k];
    }
    board_send(packet, link_pack(packet, LINK_AIR, &a, sizeof a));
}

static void poll_fast(uint32_t now)
{
    if (now - s.fast_ms < FAST_MS)
        return;
    float dt = fminf(0.5f, (float)(now - s.fast_ms) / 1000);
    s.fast_ms = now;
    read_air(dt);
    s.v = board_supplies();
    watch_input();
    watch_heat();
    pump_out_t po;
    pump_tick(&s.pump, s.speed, s.v.input_v, s.v.pump_v, dt, &po);
    board_pump(po.enable, po.set_v);
    bias_out_t bo;
    bias_tick(&s.bias, bias_volts(s.cfg.violet_v, s.cfg.violet_v_per_c, inside_temp()), s.v.bias_v, dt, &bo);
    board_bias(bo.enable, bo.set_v);
    send_air();
}

/* ---- the other processor ---- */

/* It is reset if it says nothing. Never while the lasers are on: they stop by
 * themselves first, when its samples are missing. */
static void poll_counter(uint32_t now)
{
    if (s.in_reset) {
        if (now - s.boot_ms >= RESET_MS) {
            board_counter_reset(false);
            s.in_reset = false;
        }
        return;
    }
    if (s.sensors_seen && s.ms - s.sensors_ms < 1000) {
        s.boot_ms = now;
        s.boot_wait = COUNTER_BOOT_MS;
    } else if (now - s.boot_ms >= s.boot_wait && really_off()) {
        board_counter_reset(true);
        s.in_reset = true;
        s.fault = true;
        s.boot_ms = now;
        if (s.boot_wait < COUNTER_BOOT_MAX_MS)
            s.boot_wait *= 2;
    }
}

void control_byte(uint8_t b)
{
    link_sensors_t in;
    switch (link_feed(&s.link, b)) {
    case LINK_SENSORS:
        if (link_struct(&s.link, &in, sizeof in) && in.samples != s.samples) {
            s.samples = in.samples;
            uint32_t key = board_lock();
            s.stray = fmaxf(in.stray, in.violet);
            if (isnan(in.stray) || isnan(in.violet))
                s.stray = NAN;
            s.sensors_ms = s.ms;
            s.sensors_seen = true;
            board_unlock(key);
        }
        break;
    case LINK_COMMAND:
        if (s.link.length < COMMAND_MAX)
            control_command((char *)s.link.data);
        else
            answer("line too long");
        break;
    default:
        break;
    }
}

/* ---- main loop ---- */

/* Keep in flash that the switches must be seen open, and a lock. Clearing
 * must_see_open waits until that is stored. */
static void poll_keep(uint32_t now)
{
    if (!really_off() || (s.keep_failed && now - s.keep_ms < KEEP_RETRY_MS))
        return;
    bool needed = s.lasers.must_see_open && !s.lasers.seen_open;
    keep_t want = {needed, (uint8_t)s.lasers.locked};
    if (want.must_see_open != s.kept.must_see_open || want.locked != s.kept.locked) {
        s.keep_failed = !board_keep(want);
        s.keep_ms = now;
        if (s.keep_failed) {
            event("flash", "could not store that the lasers must stay off");
            return;
        }
        s.kept = want;
    }
    if (!needed && s.lasers.must_see_open) {
        uint32_t key = board_lock();
        if (s.lasers.seen_open && lasers_off())
            s.lasers.must_see_open = false;
        board_unlock(key);
    }
}

static const char *why_line(void)
{
    static char text[220];
    int k = s.lasers.why_laser;
    text[0] = 0;
    if (k >= 0) {
        strcpy(text, laser_names[k]);
        strcat(text, " laser: ");
    }
    strncat(text, lasers_why_text(s.lasers.why), sizeof text - strlen(text) - 1);
    return text;
}

static void poll_events(void)
{
    lasers_state_t now = s.lasers.state;
    uint32_t stops = s.lasers.stops;
    if (stops != s.shown_stops) {
        event("lasers off", why_line());
        s.fault |= s.lasers.why > WHY_TIME_UP;
    } else if (now != s.shown_state && now == LASERS_ON && s.shown_state != LASERS_ON) {
        event("lasers on", "");
    }
    s.shown_stops = stops;
    s.shown_state = now;
    if (s.pump.fault != s.shown_pump) {
        if (s.pump.fault != PUMP_OK && s.measuring == M_IDLE)
            event("pump off", pump_fault_text(s.pump.fault));
        s.fault |= s.pump.fault != PUMP_OK;
        s.shown_pump = s.pump.fault;
    }
}

/* "laser store" waits until each laser was read alone. */
static void poll_store(void)
{
    if (!s.storing)
        return;
    if (s.lasers.state != LASERS_ON) {
        s.storing = STORE_NO;
        answer("the lasers went off");
        return;
    }
    if (s.storing == STORE_ASK) { /* refused while a check of one laser runs */
        if (!lasers_read_trap(&s.lasers))
            s.storing = STORE_WAIT;
        return;
    }
    if (!s.lasers.store_done)
        return;
    s.storing = STORE_NO;
    lasers_cfg_t c = s.cfg.lasers;
    const char *e = NULL;
    for (int k = 0; k < LASERS && !e; k++)
        if (s.lasers.target_ma[k] > 0)
            e = lasers_store_point(&c, k, s.lasers.target_ma[k] + s.lasers.trim_ma[k], s.lasers.probe_v[k]);
    if (!e) {
        s.cfg.lasers = c;
        apply();
    }
    answer(e);
}

void control_poll(void)
{
    uint32_t now = board_ms();
    poll_keep(now);
    poll_fast(now);
    poll_close();
    poll_autostart(now);
    poll_measuring(now);
    poll_events();
    poll_store();
    poll_counter(now);
    board_leds(s.measuring == M_COUNT, s.fault);
}

/* ---- commands ---- */

static void send_status(void)
{
    static const char *const names[] = {"idle", "starting pump", "starting lasers", "settling", "counting"};
    report_begin(&rep, "status");
    report_text(&rep, "control_version", CONTROL_VERSION);
    report_text(&rep, "state", names[s.measuring]);
    report_text(&rep, "lasers", lasers_state_text(s.lasers.state));
    if (s.lasers.state <= LASERS_CUT_TEST)
        report_text(&rep, "lasers_reason", why_line());
    report_text(&rep, "locked", s.lasers.locked ? lasers_why_text(s.lasers.locked) : "");
    report_bool(&rep, "cover_must_be_opened", s.lasers.must_see_open && !s.lasers.seen_open);
    float v[LASERS];
#define EACH(name, x, digits) do { for (int k = 0; k < LASERS; k++) v[k] = (x); \
        report_list(&rep, name, v, LASERS, digits); } while (0)
    EACH("laser_ma", s.lasers.current_ma[k], 1);
    EACH("laser_target_ma", s.lasers.target_ma[k], 1);
    EACH("laser_trim_ma", s.lasers.trim_ma[k], 2);
    EACH("laser_c", s.lasers.temp_c[k], 1);
    EACH("light", s.lasers.light[k], 3);
    EACH("full_jumper", (float)s.lasers.jumper_on[k], 0);
#undef EACH
    report_num(&rep, "stray", s.stray, 4);
    report_num(&rep, "speed_m_s", s.speed, 2);
    report_num(&rep, "nozzle_pa", s.pressure_drop, 0);
    report_num(&rep, "sample_cm3_s", s.sample_flow, 3);
    report_num(&rep, "pump_v", s.v.pump_v, 2);
    report_num(&rep, "pump_turned_v", s.pump.turned_v, 2);
    report_text(&rep, "pump_fault", pump_fault_text(s.pump.fault));
    report_num(&rep, "violet_sensor_v", s.v.bias_v, 1);
    report_num(&rep, "input_v", s.v.input_v, 2);
    report_num(&rep, "supply_9v", s.v.v9, 2);
    report_num(&rep, "supply_6v", s.v.v6, 2);
    report_num(&rep, "inside_c", s.air_temp, 1);
    report_num(&rep, "pressure_hpa", s.air_pa / 100, 1);
    report_num(&rep, "humidity", s.air_rh, 0);
    report_num(&rep, "link_errors", s.link.bad, 0);
    report_send(&rep);
}

static void send_settings(void)
{
    report_begin(&rep, "settings");
    for (int i = 0; i < setting_count; i++)
        report_num(&rep, setting_list[i].name, setting_get(&s.cfg, &setting_list[i]), 4);
    report_list(&rep, "limit_ma", s.cfg.lasers.limit_ma, LASERS, 1);
    for (int k = 0; k < LASERS; k++) {
        static const char *const names[LASERS][2] = {{"green_trap_ma", "green_trap_v"}, {"red_trap_ma", "red_trap_v"},
                                                     {"violet_trap_ma", "violet_trap_v"}};
        report_list(&rep, names[k][0], s.cfg.lasers.point_ma[k], s.cfg.lasers.points[k], 1);
        report_list(&rep, names[k][1], s.cfg.lasers.point_v[k], s.cfg.lasers.points[k], 4);
    }
    report_num(&rep, "stray", s.cfg.lasers.stray, 4);
    report_list(&rep, "stray_ma", s.cfg.lasers.stray_ma, LASERS, 1);
    report_send(&rep);
}

/* The whole word must be a number: "80mA" is not. */
static bool number(const char *w, float *v)
{
    char *end;
    *v = strtof(w, &end);
    return end != w && !*end && isfinite(*v);
}

static int which(const char *w)
{
    for (int k = 0; k < LASERS; k++)
        if (!strcmp(w, laser_names[k]))
            return k;
    return -1;
}

static const char not_number[] = "give plain numbers, such as: laser on 60 65 90";

static const char *laser_command(char **w, int n)
{
    float ma[LASERS] = {0};
    const char *what = n > 1 ? w[1] : "";
    if (!strcmp(what, "off")) {
        stop_all();
        return NULL;
    }
    if (s.measuring != M_IDLE)
        return "measuring: stop first";
    s.fault = false;
    bool test = n == 6 && !strcmp(what, "test") && !strcmp(w[5], "resistors");
    if (test || (n == 5 && !strcmp(what, "on"))) {
        for (int k = 0; k < LASERS; k++)
            if (!number(w[2 + k], &ma[k]))
                return not_number;
        return lasers_start(&s.lasers, test ? LASERS_TEST : LASERS_NORMAL, ma);
    }
    if (!strcmp(what, "test"))
        return "unplug all three lasers, fit the 10 ohm resistors, then: laser test GREEN RED VIOLET resistors";
    if (n == 4 && !strcmp(what, "focus")) {
        int k = which(w[2]);
        if (k < 0 || !number(w[3], &ma[k]))
            return "such as: laser focus green 60";
        return lasers_start(&s.lasers, LASERS_FOCUS, ma);
    }
    if (n == 2 && !strcmp(what, "unlock"))
        return lasers_unlock(&s.lasers);
    if (n == 2 && !strcmp(what, "store")) {
        if (s.lasers.state != LASERS_ON || s.lasers.mode != LASERS_NORMAL)
            return "needs the lasers on";
        s.storing = STORE_ASK;
        return "";
    }
    if (n == 3 && !strcmp(what, "stray") && !strcmp(w[2], "store")) {
        const char *e = lasers_store_stray(&s.cfg.lasers, &s.lasers);
        if (!e)
            apply();
        return e;
    }
    if (!lasers_off())
        return "lasers are on: switch them off first";
    if (n == 3 && !strcmp(what, "stray") && !strcmp(w[2], "clear")) {
        s.cfg.lasers.stray = 0;
    } else if (n == 3 && !strcmp(what, "forget") && which(w[2]) >= 0) {
        s.cfg.lasers.points[which(w[2])] = 0;
    } else if (n == 4 && !strcmp(what, "limit") && which(w[2]) >= 0) {
        if (!number(w[3], &ma[0]))
            return "such as: laser limit green 110";
        const char *e = settings_limit(&s.cfg, which(w[2]), ma[0]);
        if (e)
            return e;
    } else {
        return "try: help";
    }
    apply();
    return NULL;
}

static const char *pump_command(bool on)
{
    if (s.measuring != M_IDLE)
        return "measuring: stop first";
    if (!on) {
        pump_stop(&s.pump);
        return NULL;
    }
    if (s.input_low)
        return "supply voltage low";
    if (inside_temp() > PUMP_HOTTEST_C)
        return "too hot inside";
    s.fault = false;
    s.shown_pump = s.pump.fault = PUMP_OK;
    pump_start(&s.pump, s.cfg.speed, s.cfg.pump_start_v);
    return NULL;
}

static const char *set_time(const char *w)
{
    char *end;
    unsigned long long t = strtoull(w, &end, 10);
    if (*end || t < CLOCK_MIN || t > CLOCK_MAX)
        return "give the seconds since 1970, as from: date +%s";
    if (!clock_set((uint32_t)t))
        return "the clock does not run: its crystal is missing or broken";
    event("time set", "");
    return NULL;
}

static const char *store_settings(void)
{
    /* Writing flash holds up the processor for some 25 ms. */
    if (!really_off() || s.measuring != M_IDLE)
        return "stop first";
    settings_seal(&s.cfg);
    return board_store_settings(&s.cfg, sizeof s.cfg) ? NULL : "could not store";
}

/* NULL: done. "": the answer comes later. */
static const char *run(char **w, int n)
{
    if (!strcmp(w[0], "laser"))
        return laser_command(w, n);
    if (!strcmp(w[0], "start") && n == 1)
        return start_measuring();
    if (!strcmp(w[0], "stop")) {
        stop_all();
        s.fault = s.autostart = false;
        return NULL;
    }
    if (!strcmp(w[0], "time") && n == 2)
        return set_time(w[1]);
    if (!strcmp(w[0], "pump") && n == 2)
        return pump_command(!strcmp(w[1], "on"));
    if (!strcmp(w[0], "set") && n == 3) {
        const setting_t *it = setting_find(w[1]);
        float v;
        if (!it || !number(w[2], &v))
            return "try: get";
        if (s.measuring != M_IDLE || !lasers_off())
            return "stop first";
        const char *e = v > 0 && !strcmp(w[1], "autostart") ? autostart_ready() : NULL;
        if (!e)
            e = setting_set(&s.cfg, it, v);
        if (!e)
            apply();
        return e;
    }
    if (!strcmp(w[0], "save") && n == 1)
        return store_settings();
    if (!strcmp(w[0], "defaults") && n == 1) {
        if (!lasers_off() || s.measuring != M_IDLE)
            return "stop first";
        settings_defaults(&s.cfg);
        apply();
        return NULL;
    }
    return "try: help";
}

void control_command(char *line)
{
    char *w[7];
    int n = 0;
    for (char *t = strtok(line, " \t\r\n"); t && n < 7; t = strtok(NULL, " \t\r\n"))
        w[n++] = t;
    if (!n)
        return;
    poll_events(); /* a stop just before this command must still be told */
    if (!strcmp(w[0], "status")) {
        send_status();
    } else if (!strcmp(w[0], "get")) {
        send_settings();
    } else {
        const char *e = run(w, n);
        if (!e || *e)
            answer(e);
    }
}

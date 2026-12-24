#include "control.h"
#include "air.h"
#include "battery.h"
#include "bias.h"
#include "clock.h"
#include "control_board.h"
#include "cooling.h"
#include "link.h"
#include "outside.h"
#include "permit.h"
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
#define AUTOSTART_MS 10000u
#define AWAY_LEAST_S 60u          /* after a shorter power cut it does not start by itself */
#define FAN_AGAIN_MS 600000u      /* try a stuck fan again, so that the battery can charge */
#define INPUT_LOW_V 10.5f         /* as in lasers.c */
#define INPUT_BACK_V 11.0f

#define AIM_REF_LEAST_V 0.05f     /* with the blank pin at least this much light, or the shares are too rough */
#define AIM_MOST 1.25f            /* a pin can't give more light than none */
#define FLOW_SETTLE_MS 3000u
#define FLOW_READ_MS 5000u
#define PUMP_BODY_C 55.0f         /* the pump's own thermistor */

typedef enum { M_IDLE, M_AIR, M_LASERS, M_SETTLE, M_COUNT } measure_t;

/* A start that was asked for. It waits while the instrument warns. */
typedef struct {
    enum { ASK_NOTHING, ASK_MEASURE, ASK_LASERS } what;
    lasers_mode_t mode;
    float ma[LASERS];
    uint32_t ms;
} ask_t;

static struct {
    settings_t cfg;
    lasers_t lasers;
    pump_t pump;
    bias_t bias;
    link_t link;
    fan_t fan;
    battery_t battery;
    permit_t permit;               /* the timer interrupt moves it on */
    volatile bool busy;            /* for it */
    volatile bool was_open;        /* the cover, since the start was asked for */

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
    ask_t ask;
    uint32_t presses;
    bool was_empty, warned_low;
    bool keep_failed, fault, input_low, close_due;
    enum { STORE_NO, STORE_ASK, STORE_WAIT } storing;
    uint32_t samples;              /* of the last packet */
    uint32_t boot_ms, boot_wait;
    bool in_reset;
    bool away_short;              /* the power came back within AWAY_LEAST_S, or the clock doesn't tell */
    uint32_t fan_ms;              /* when the fan was found stuck */
    bool fan_told;
    bool autostart;                /* still to do after this power-up */
    uint32_t born_ms;
    float pressure_drop, speed, sample_flow, flow_temp, nozzle_temp;
    float inside_c, air_pa, inside_rh;
    float air_temp, air_rh;        /* outside the box */
    float pump_c;
    float far_s;                   /* the speed has been off by more than 10% */
    bool weather_found;
    bme_cal_t weather_cal;
    supplies_t v;
    link_guide_t guide;            /* the last step of the guided calibration */
    uint32_t guide_ms, told_ms;
    float guide_flow, guide_speed;
    int guide_n;
    bool save_due;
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

/* Somebody has to come and look, so commands can't start it again before a
 * press of the button. */
static void set_fault(void)
{
    s.fault = true;
    permit_end(&s.permit);
}

static bool busy(void) { return s.measuring != M_IDLE || !lasers_off() || s.pump.state != PUMP_OFF || s.ask.what; }

void control_init(void)
{
    memset(&s, 0, sizeof s);
    bool loaded = settings_load(&s.cfg, board_stored_settings());
    s.kept = board_kept();
    lasers_init(&s.lasers, &s.cfg.lasers, s.kept.must_see_open, (lasers_why_t)s.kept.locked);
    pump_init(&s.pump);
    bias_stop(&s.bias);
    s.speed = s.sample_flow = s.flow_temp = s.nozzle_temp = s.pressure_drop = NAN;
    s.inside_c = s.air_pa = s.inside_rh = s.air_temp = s.air_rh = s.pump_c = NAN;
    s.stray = NAN;
    fan_init(&s.fan);
    battery_init(&s.battery);
    permit_init(&s.permit);
    s.was_empty = s.kept.empty;
    uint8_t a[26], b[7];
    s.weather_found = board_read_air_cal(a, b);
    if (s.weather_found)
        bme_parse_cal(&s.weather_cal, a, b);
    uint32_t now = clock_now(), last = board_last_alive();
    s.away_short = !now || now - last < AWAY_LEAST_S || now < last;
    board_alive(now);
    s.autostart = s.cfg.autostart > 0 && board_power_up() && !s.kept.empty;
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
    /* With the lasers off, COVER_MID is high while both switches are open. A
     * switch that opens while they are on is a fault, which ends the permission too. */
    bool open = s.lasers.state == LASERS_CUT_TEST || s.lasers.open_ms > 20;
    s.was_open |= open;
    permit_tick(&s.permit, board_button(), open, s.busy);
    board_trig(out->steady && s.trig_ok);
}

void control_cover_interrupt(void)
{
    board_trig(false);
    lasers_cover_interrupt(&s.lasers);
}

/* ---- measuring ---- */

static const char fan_text[] = "the cooling fan does not turn: is it blocked or unplugged?";

static void enter(measure_t m) { s.measuring = m; s.state_ms = board_ms(); s.trig_ok = false; }

static void stop_all(void)
{
    s.ask.what = ASK_NOTHING;
    if (s.guide.state == GUIDE_WORKING)
        s.guide.state = GUIDE_FAILED;
    enter(M_IDLE);
    board_trig(false);
    lasers_stop(&s.lasers);
    pump_stop(&s.pump);
    bias_stop(&s.bias);
}

static void abort_measuring(const char *why)
{
    stop_all();
    set_fault();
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
    if (s.battery.empty)
        return "battery empty: plug in the supply";
    s.fault = false;
    fan_forgive(&s.fan);
    s.was_open = false;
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
    if (!clock_now())
        return "autostart needs the clock: set it with time";
    return s.cfg.lasers.stray > 0 ? NULL : "autostart needs the stored stray light: laser stray store";
}

/* A weak battery or a fault can make the supply come and go. Then somebody has
 * to come and start it. */
static const char *supply_doubtful(void)
{
    if (s.away_short)
        return "no autostart: the power was away for less than a minute";
    if (!s.battery.known)
        return "no autostart: the battery charger does not answer";
    return s.battery.external || !battery_low(&s.battery) ? NULL : "no autostart: battery low";
}

/* Once after a power-up, and never again after a stop */
static void poll_autostart(uint32_t now)
{
    if (s.autostart && s.cfg.aim_step) {
        s.autostart = false;
        event("autostart", "no autostart: an aiming step is open, and a pin may be in. Finish it, or send: aim end");
    }
    if (!s.autostart || now - s.born_ms < AUTOSTART_MS)
        return;
    s.autostart = false;
    if (s.measuring != M_IDLE || !lasers_off())
        return;
    const char *e = autostart_ready();
    if (!e)
        e = supply_doubtful();
    if (!e)
        e = start_measuring();
    if (e)
        set_fault();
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
    if (s.fan.blocked) {
        abort_measuring(fan_text);
        return;
    }
    if (s.measuring == M_AIR && s.was_open) { /* closing it must not bring light */
        abort_measuring("the cover is open, or was opened");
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
        if (pump_steady(&s.pump) && bias_steady(&s.bias) && fan_turns(&s.fan)) {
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

static float inside_temp(void) { return isnan(s.inside_c) ? s.nozzle_temp : s.inside_c; }

static void read_air(float dt)
{
    uint8_t raw[9];
    float pa, t, h;
    float air_pa = isnan(s.air_pa) ? 101325.0f : s.air_pa, air_c = isnan(inside_temp()) ? 25 : inside_temp();
    if (board_read_nozzle(raw) && nozzle_parse(raw, &pa, &t)) {
        s.pressure_drop = pa;
        s.nozzle_temp = t;
        s.speed = nozzle_speed(pa, air_density(air_pa, air_c, isnan(s.inside_rh) ? 40 : s.inside_rh), s.cfg.speed_factor);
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
            s.inside_c = t;
            s.air_pa = pa;
            s.inside_rh = h;
        } else {
            s.inside_c = s.air_pa = s.inside_rh = NAN;
        }
        board_wires(BUS_AIR);
        if (!outside_read(&s.air_temp, &s.air_rh))
            s.air_temp = s.air_rh = NAN;
        board_wires(BUS_POWER);
        battery_poll(&s.battery, !s.fan.blocked, 1);
        board_alive(clock_now());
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

/* Stops before the power board cuts everything off. After that the instrument
 * does not start by itself until someone has pressed the button. */
static void watch_battery(void)
{
    if (s.battery.empty && !s.was_empty) {
        s.was_empty = true;
        if (s.measuring != M_IDLE)
            abort_measuring("battery empty");
        else
            stop_all();
        s.autostart = false;
        s.close_due = true;
    }
    if (battery_low(&s.battery) && !s.warned_low)
        event("battery", "low: plug in the supply");
    s.warned_low = battery_low(&s.battery);
}

static float hottest(void)
{
    float t = isnan(inside_temp()) ? 0 : inside_temp();
    for (int k = 0; k < LASERS; k++) {
        if (isnan(s.lasers.temp_c[k]) && s.lasers.target_ma[k] > 0)
            return NAN;
        t = fmaxf(t, s.lasers.temp_c[k]);
    }
    return fmaxf(t, s.pump_c);
}

static void watch_fan(float dt)
{
    s.busy = busy();
    fan_tick(&s.fan, s.busy || s.battery.charging, hottest(), board_fan_pulses(), dt);
    board_fan(s.fan.share);
    if (!s.fan.blocked) {
        s.fan_told = false;
    } else if (!s.fan_told) {
        s.fan_told = true;
        s.fan_ms = s.ms;
        if (s.battery.charging)
            event("charging stopped", fan_text);
    } else if (!s.busy && s.ms - s.fan_ms >= FAN_AGAIN_MS) {
        fan_forgive(&s.fan);
    }
    if (s.fan.blocked && s.measuring == M_IDLE && s.busy) {
        stop_all();
        set_fault();
        event("stopped", fan_text);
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
    s.pump_c = ntc_celsius(board_pump_ratio());
    bool body = s.pump_c > PUMP_BODY_C;
    if (!(body || inside_temp() > PUMP_HOTTEST_C) || s.pump.state == PUMP_OFF)
        return;
    const char *why = body ? "the pump is too hot: above 55 C it must not run" : "too hot inside: above 50 C the pump must not run";
    if (s.measuring != M_IDLE) {
        abort_measuring(why);
    } else {
        pump_stop(&s.pump);
        event("pump off", why);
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
    if (isnan(s.air_pa))
        f |= AIR_NO_WEATHER;
    if (isnan(s.air_temp))
        f |= AIR_NO_OUTSIDE;
    if (isnan(s.pump_c))
        f |= AIR_NO_PUMP_TEMP;
    if (battery_low(&s.battery))
        f |= AIR_BATTERY_LOW;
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

static float starts_in(void)
{
    return s.ask.what ? fmaxf(0.1f, (float)(int32_t)(s.ask.ms + PERMIT_WARN_MS - board_ms()) / 1000) : 0;
}

static uint32_t state_bits(void)
{
    return (s.permit.given ? STATE_PERMIT : 0u) | (s.battery.known && s.battery.external ? STATE_EXTERNAL : 0u) |
           (s.battery.charging ? STATE_CHARGING : 0u) | (s.fault ? STATE_FAULT : 0u) | (s.busy ? STATE_BUSY : 0u);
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
        .state = state_bits(),
        .starts_in_s = starts_in(),
        .inside_c = inside_temp(),
        .fan_rpm = s.fan.rpm,
        .battery = s.battery.percent,
        .minutes = s.battery.minutes,
    };
    a.flags = flags(a.unix_s);
    for (int k = 0; k < LASERS; k++) {
        a.laser_ma[k] = s.lasers.current_ma[k];
        a.light[k] = s.lasers.light[k];
    }
    board_send(packet, link_pack(packet, LINK_AIR, &a, sizeof a));
}

static void send_guide(uint32_t now)
{
    static uint8_t packet[sizeof(link_calibration_t) + sizeof(link_guide_t) + LINK_EXTRA];
    link_guide_t *g = &s.guide;
    g->version = LINK_VERSION;
    g->have_ref = 0;
    for (int k = 0; k < LASERS; k++)
        g->have_ref |= (uint32_t)(s.cfg.aim_ref_v[k] > 0) << k;
    g->done = s.cfg.calibration.done;
    g->aim_step = s.cfg.aim_step;
    g->turn = s.cfg.aim_turn;
    g->was_far = s.cfg.aim_far;
    board_send(packet, link_pack(packet, LINK_GUIDE, g, sizeof *g));
    if (now - s.told_ms >= 1000) {
        s.told_ms = now;
        board_send(packet, link_pack(packet, LINK_CALIBRATION, &s.cfg.calibration, sizeof s.cfg.calibration));
    }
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
    watch_battery();
    watch_heat();
    watch_fan(dt);
    pump_out_t po;
    pump_tick(&s.pump, s.speed, s.v.input_v, s.v.pump_v, dt, &po);
    board_pump(po.enable, po.set_v);
    bias_out_t bo;
    bias_tick(&s.bias, bias_volts(s.cfg.violet_v, s.cfg.violet_v_per_c, inside_temp()), s.v.bias_v, dt, &bo);
    board_bias(bo.enable, bo.set_v);
    send_air();
    send_guide(now);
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
        set_fault();
        s.boot_ms = now;
        if (s.boot_wait < COUNTER_BOOT_MAX_MS)
            s.boot_wait *= 2;
    }
}

static void take_calibration(const link_calibration_t *c);

void control_byte(uint8_t b)
{
    link_sensors_t in;
    link_calibration_t cal;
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
    case LINK_CALIBRATION:
        if (link_struct(&s.link, &cal, sizeof cal))
            take_calibration(&cal);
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
    keep_t want = {needed, (uint8_t)s.lasers.locked, s.was_empty};
    if (want.must_see_open != s.kept.must_see_open || want.locked != s.kept.locked || want.empty != s.kept.empty) {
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
        if (s.lasers.why > WHY_TIME_UP)
            set_fault();
    } else if (now != s.shown_state && now == LASERS_ON && s.shown_state != LASERS_ON) {
        event("lasers on", "");
    }
    s.shown_stops = stops;
    s.shown_state = now;
    if (s.pump.fault != s.shown_pump) {
        if (s.pump.fault != PUMP_OK && s.measuring == M_IDLE)
            event("pump off", pump_fault_text(s.pump.fault));
        if (s.pump.fault != PUMP_OK)
            set_fault();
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

/* ---- guided calibration ---- */

static const char *const pins[PINS] = {"blank", "height", "centre"};

static void undo(uint32_t bits)
{
    s.cfg.calibration.done &= ~bits;
    if (bits & (DONE_FLOW | DONE_CHECKED))
        s.cfg.calibrated = 0;
}

static void did(uint32_t bits)
{
    s.cfg.calibration.done |= bits;
    uint32_t both = DONE_FLOW | DONE_CHECKED;
    if ((s.cfg.calibration.done & both) == both)
        s.cfg.calibrated = 1;
    s.save_due = true;
}

static void guide_end(const char *error)
{
    s.guide.state = error ? GUIDE_FAILED : GUIDE_DONE;
    permit_end(&s.permit); /* each reading needs its own press */
    if (error) {
        answer(error);
        return;
    }
    report_begin(&rep, s.guide.job == GUIDE_AIM ? "aim" : "flow");
    if (s.guide.job == GUIDE_AIM) {
        report_text(&rep, "laser", laser_names[s.guide.laser]);
        report_text(&rep, "pin", pins[s.guide.pin]);
        report_num(&rep, "light_percent", s.guide.share * 100, 1);
        report_num(&rep, "full_light_v", s.cfg.aim_ref_v[s.guide.laser], 4);
    } else {
        report_num(&rep, "cm3_min", s.guide.flow, 1);
        report_num(&rep, "wanted_cm3_min", FLOW_CM3_MIN, 0);
        report_num(&rep, "speed", s.guide.speed, 4);
    }
    report_bool(&rep, "passed", s.guide.passed);
    report_send(&rep);
}

static void new_step(uint32_t step)
{
    if (step == s.cfg.aim_step)
        return;
    s.cfg.aim_step = step;
    s.cfg.aim_turn = TURN_HOUR;
    s.cfg.aim_far = 0;
    s.cfg.aim_side = 0;
}

/* Is this share good? A height that was missed goes on with a smaller turn
 * each time it changed sides. When even the smallest turn goes past the
 * middle, it can't get better. */
static bool good_aim(uint32_t pin, float share)
{
    int side = share < AIM_EDGE(pin) ? -1 : share > 1 - AIM_EDGE(pin) ? 1 : 0;
    if (pin == PIN_CENTRE) {
        s.cfg.aim_far |= share < AIM_FAR || share > 1 - AIM_FAR;
        return !side;
    }
    bool turned = side && side == -s.cfg.aim_side, last = s.cfg.aim_turn == TURN_FRONT;
    if (!side || (turned && last)) {
        s.cfg.aim_turn = TURN_HOUR;
        s.cfg.aim_side = 0;
        return true;
    }
    s.cfg.aim_turn += turned;
    s.cfg.aim_side = side;
    return false;
}

/* The sheets moved, or may have: numbers from the spheres no longer hold. */
static void aim_result(void)
{
    uint32_t k = s.guide.laser, pin = s.guide.pin;
    float v = s.lasers.probe_v[k];
    s.save_due = true; /* a bad reading and the step must outlast a power cut too */
    if (pin == PIN_BLANK) {
        if (!(v >= AIM_REF_LEAST_V)) {
            guide_end(isnan(v) ? "too much light at the beam trap for this reading"
                               : "hardly any light at the beam trap: is another pin in, or is the laser far off?");
            return;
        }
        s.cfg.aim_ref_v[k] = v;
        s.guide.share = 1;
        s.guide.passed = true;
    } else {
        float share = fmaxf(0, v / s.cfg.aim_ref_v[k]);
        if (!(share < AIM_MOST)) {
            guide_end("more light than with the blank pin: measure with the blank pin again");
            return;
        }
        s.guide.share = share;
        s.guide.passed = good_aim(pin, share);
        if (s.guide.passed)
            did(AIM_BIT(k, pin));
        else
            undo(AIM_BIT(k, pin) | DONE_SPHERES | DONE_CHECKED);
    }
    guide_end(NULL);
}

static void poll_guide(uint32_t now)
{
    if (s.save_due && really_off() && s.measuring == M_IDLE) {
        s.save_due = false;
        settings_seal(&s.cfg);
        if (!board_store_settings(&s.cfg, sizeof s.cfg))
            event("flash", "could not store the calibration");
    }
    if (s.guide.state != GUIDE_WORKING)
        return;
    if (s.guide.job == GUIDE_AIM) {
        if (!lasers_off())
            return;
        if (s.lasers.why == WHY_READ && s.lasers.store_done)
            aim_result();
        else
            guide_end(why_line());
        return;
    }
    if (s.pump.state == PUMP_OFF) {
        guide_end(pump_fault_text(s.pump.fault));
        return;
    }
    if (s.guide_ms && now - s.guide_ms >= FLOW_SETTLE_MS && s.fast_ms == now) {
        s.guide_flow += s.sample_flow;
        s.guide_speed += s.speed;
        s.guide_n++;
    }
    if (!s.guide_ms) {
        if (pump_steady(&s.pump))
            s.guide_ms = now;
        else if (now - s.state_ms > AIR_WAIT_MS)
            stop_all(), guide_end("the air speed did not settle");
        return;
    }
    if (now - s.guide_ms < FLOW_SETTLE_MS + FLOW_READ_MS)
        return;
    stop_all();
    s.guide.flow = 60 * s.guide_flow / (float)s.guide_n;
    s.guide.speed = s.guide_speed / (float)s.guide_n / s.cfg.speed;
    if (!isfinite(s.guide.flow) || !isfinite(s.guide.speed)) {
        guide_end(isfinite(s.guide.speed) ? "the flow sensor does not answer" : "the nozzle's pressure sensor does not answer");
        return;
    }
    s.guide.passed = fabsf(s.guide.flow / FLOW_CM3_MIN - 1) <= FLOW_SHARE && fabsf(s.guide.speed - 1) <= 0.03f;
    if (s.guide.passed)
        did(DONE_FLOW);
    else
        undo(DONE_FLOW), s.save_due = true;
    guide_end(NULL);
}

static void take_calibration(const link_calibration_t *c)
{
    if (!link_calibration_ok(c))
        return;
    if (c->done & DONE_SPHERES) {
        uint32_t done = s.cfg.calibration.done;
        s.cfg.calibration = *c;
        s.cfg.calibration.done = done;
        undo(DONE_CHECKED);
        did(DONE_SPHERES);
    } else if (c->done & DONE_CHECKED && s.cfg.calibration.done & DONE_SPHERES) {
        did(DONE_CHECKED);
    }
}

static const char *guide_ready(void)
{
    if (s.measuring != M_IDLE || s.ask.what || !lasers_off())
        return "stop first";
    if (s.input_low)
        return "supply voltage low";
    if (s.battery.empty)
        return "battery empty: plug in the supply";
    return NULL;
}

/* Someone has to stand next to it: only right after a press, and for one
 * reading. */
static const char *aim_command(int laser, const char *pin)
{
    uint32_t p = 0;
    while (p < PINS && strcmp(pin, pins[p]))
        p++;
    if (laser < 0 || p == PINS)
        return "such as: aim green height";
    const char *e = guide_ready();
    if (e)
        return e;
    if (!permit_near(&s.permit))
        return "press button 1 on the instrument first";
    if (p != PIN_BLANK && !(s.cfg.aim_ref_v[laser] > 0))
        return "measure this laser with the blank pin first";
    float ma[LASERS] = {0};
    ma[laser] = laser_drivers[laser].shine_ma;
    pump_stop(&s.pump);
    bias_stop(&s.bias);
    fan_forgive(&s.fan);
    s.lasers.store_done = false;
    e = lasers_start(&s.lasers, LASERS_AIM, ma);
    if (e)
        return e;
    s.fault = false;
    s.guide = (link_guide_t){.job = GUIDE_AIM, .state = GUIDE_WORKING, .laser = (uint32_t)laser, .pin = p, .share = NAN};
    new_step(1 + PINS * (uint32_t)laser + p);
    return NULL;
}

static const char *flow_command(void)
{
    const char *e = guide_ready();
    if (!e && inside_temp() > PUMP_HOTTEST_C)
        e = "too hot inside";
    if (e)
        return e;
    permit_end(&s.permit); /* the press was for this, not for the lasers */
    s.fault = false;
    s.shown_pump = s.pump.fault = PUMP_OK;
    fan_forgive(&s.fan);
    pump_start(&s.pump, s.cfg.speed, s.cfg.pump_start_v);
    s.guide = (link_guide_t){.job = GUIDE_FLOW, .state = GUIDE_WORKING, .flow = NAN, .speed = NAN};
    s.guide_ms = 0;
    s.guide_flow = s.guide_speed = 0;
    s.guide_n = 0;
    s.state_ms = board_ms();
    return NULL;
}

/* ---- who may start ---- */

static const char *go(const ask_t *a)
{
    return a->what == ASK_MEASURE ? start_measuring() : lasers_start(&s.lasers, a->mode, a->ma);
}

/* Every command that switches lasers on comes through here. */
static const char *ask_start(ask_t a)
{
    if (!s.permit.given)
        return "press button 1 on the instrument first";
    if (permit_near(&s.permit))
        return go(&a);
    if (a.what == ASK_MEASURE && s.measuring != M_IDLE)
        return "already measuring";
    if (s.ask.what)
        return "already starting";
    a.ms = board_ms();
    s.ask = a;
    event("starting", "the lasers come on in 10 s or more");
    return NULL;
}

static void poll_ask(uint32_t now)
{
    if (!s.ask.what)
        return;
    if (!s.permit.given) {
        s.ask.what = ASK_NOTHING;
        event("stopped", "the permission to start was taken back");
    } else if (now - s.ask.ms >= PERMIT_WARN_MS) {
        ask_t a = s.ask;
        s.ask.what = ASK_NOTHING;
        const char *e = go(&a);
        if (e) {
            set_fault();
            event("stopped", e);
        }
    }
}

static void poll_button(void)
{
    if (s.permit.presses != s.presses) {
        s.presses = s.permit.presses;
        s.was_empty = s.autostart = false;
        if (busy()) {
            permit_end(&s.permit); /* it may have started since s.busy was set */
            stop_all();
            s.fault = false;
        }
        event("button", s.permit.given ? "starts are allowed" : "starts are not allowed");
    }
}

void control_poll(void)
{
    uint32_t now = board_ms();
    poll_button();
    poll_ask(now);
    poll_keep(now);
    poll_fast(now);
    poll_close();
    poll_autostart(now);
    poll_measuring(now);
    poll_events();
    poll_store();
    poll_guide(now);
    poll_counter(now);
    /* The same pin lights the lamps outside the box. Blinking always means
     * that light is about to come. The screen shows faults. */
    board_leds(s.measuring == M_COUNT, s.ask.what || s.autostart || s.measuring == M_AIR || s.measuring == M_LASERS);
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
    report_num(&rep, "inside_c", inside_temp(), 1);
    report_num(&rep, "pump_c", s.pump_c, 1);
    report_num(&rep, "fan_rpm", s.fan.rpm, 0);
    report_text(&rep, "power", !s.battery.known ? "unknown" : s.battery.charging ? "plug, charging" : s.battery.external ? "plug" : "battery");
    report_num(&rep, "battery_percent", s.battery.percent, 0);
    report_num(&rep, "battery_minutes", s.battery.minutes, 0);
    report_num(&rep, "battery_v", s.battery.volts, 2);
    report_num(&rep, "battery_a", s.battery.amps, 2);
    report_bool(&rep, "start_allowed", s.permit.given);
    report_num(&rep, "starts_in_s", starts_in(), 0);
    report_num(&rep, "air_c", s.air_temp, 1);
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

static const char *lasers_command(lasers_mode_t mode, const float ma[LASERS])
{
    if (!lasers_off()) /* other currents for lasers that are on */
        return lasers_start(&s.lasers, mode, ma);
    if (s.battery.empty)
        return "battery empty: plug in the supply";
    fan_forgive(&s.fan);
    ask_t a = {.what = ASK_LASERS, .mode = mode};
    memcpy(a.ma, ma, sizeof a.ma);
    return ask_start(a);
}

static const char *laser_command(char **w, int n)
{
    float ma[LASERS] = {0};
    const char *what = n > 1 ? w[1] : "";
    if (!strcmp(what, "off")) {
        stop_all();
        return NULL;
    }
    if (s.measuring != M_IDLE || s.ask.what)
        return "measuring: stop first";
    s.fault = false;
    bool test = n == 6 && !strcmp(what, "test") && !strcmp(w[5], "resistors");
    if (test || (n == 5 && !strcmp(what, "on"))) {
        for (int k = 0; k < LASERS; k++)
            if (!number(w[2 + k], &ma[k]))
                return not_number;
        return lasers_command(test ? LASERS_TEST : LASERS_NORMAL, ma);
    }
    if (!strcmp(what, "test"))
        return "unplug all three lasers, fit the 10 ohm resistors, then: laser test GREEN RED VIOLET resistors";
    if (n == 4 && !strcmp(what, "focus")) {
        int k = which(w[2]);
        if (k < 0 || !number(w[3], &ma[k]))
            return "such as: laser focus green 60";
        return lasers_command(LASERS_FOCUS, ma);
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
        return ask_start((ask_t){.what = ASK_MEASURE});
    if (!strcmp(w[0], "stop")) {
        stop_all();
        s.fault = s.autostart = false;
        return NULL;
    }
    if (!strcmp(w[0], "aim") && n == 3)
        return aim_command(which(w[1]), w[2]);
    if (!strcmp(w[0], "aim") && n == 2 && !strcmp(w[1], "end")) {
        s.save_due |= s.cfg.aim_step != 0;
        new_step(0);
        return NULL;
    }
    if (!strcmp(w[0], "flow") && n == 2 && !strcmp(w[1], "test"))
        return flow_command();
    if (!strcmp(w[0], "forbid") && n == 1) { /* takes back the permission to start, and ends a start under way */
        stop_all();
        permit_end(&s.permit);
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

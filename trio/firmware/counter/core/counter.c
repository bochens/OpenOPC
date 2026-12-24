#include "counter.h"
#include "card.h"
#include "clock.h"
#include "counter_board.h"
#include "front.h"
#include "gate.h"
#include "link.h"
#include "download.h"
#include "radio.h"
#include "raw.h"
#include "report.h"
#include "results.h"
#include "steps.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define SAMPLE_HZ 3e6f
#define SENSORS_MS 10u         /* the control processor hears from us this often */
#define SILENT_MS 1000u        /* longer without a word from it is a fault */
#define NEARLY_FULL (WAITING - 4u)
#define TOO_OLD (HISTORY / 4u * 3u)
#define FIND_AT 6.3f           /* noise widths, see scatter.c */
#define SMALLEST_OK 0.13f      /* um. More noise than that gets a warning */
#define REFUSED_MS 6000u       /* shown on the screen for so long */
#define FREE_MS 10000u
#define LIVE_LOW 0.9f          /* of the time that could count */

_Alignas(32) int16_t counter_past[SENSORS][HISTORY]; /* whole lines of the processor's cache */

static struct {
    finder find;
    gate_t gate;
    results_t now;
    hour_t hour;
    link_t link;
    link_air_t air;
    link_calibration_t cal;    /* what the control processor has stored */
    steps_t steps;
    uint32_t run_ms;
    char host[200];
    uint32_t host_n;
    bool store, heard, silent, measuring, close, closed, looking;
    uint32_t air_ms, sensors_ms, begun_ms;
    uint32_t live_from, open_from; /* blocks at the begin of the result */
    uint32_t missed;           /* stretches lost so far */
    uint32_t restarts, results_lost;
    double flow_ms, flow_sum, speed_sum; /* averages over the result */
    uint32_t averaged_ms;
    view_t view;
    char message[120];         /* the last fault or refusal */
    uint32_t refused_ms, free_ms;
} s;
static report_t rep;

/* The clock is the control processor's. */
bool board_clock_read(date_t *d)
{
    if (!s.heard || !s.air.unix_s)
        return false;
    *d = date_from_unix(s.air.unix_s + (board_ms() - s.air_ms) / 1000);
    return true;
}

bool board_clock_write(const date_t *d)
{
    (void)d;
    return false;
}

static void found(const particle *p, void *user)
{
    (void)user;
    uint64_t sample = p->time >> 8;
    if (!s.measuring || !gate_at(&s.gate, sample))
        return;
    if (s.steps.run == RUN_ON)
        spheres_add(p, s.find.speed);
    results_add(&s.now, p, !(s.air.flags & AIR_SPEED_FAR));
    raw_add(p, &s.find, (uint32_t)s.air.raw, s.air.unix_s);
}

/* The stored numbers from test spheres. During a run with them the spacing of
 * the sheets is not trusted. */
static void use_calibration(void)
{
    if (s.cal.version)
        finder_calibrate(&s.find, s.cal.gap, s.cal.gain, s.steps.run == RUN_ON);
}

static void begin_finder(void)
{
    finder_start(&s.find, &trio_design, counter_past, found, NULL);
    if (s.heard && s.air.speed > 0.5f && s.air.speed < 1.5f)
        s.find.speed = s.air.speed;
    use_calibration();
    gate_clear(&s.gate);
}

void counter_init(void)
{
    memset(&s, 0, sizeof s);
    card_init();
    raw_init();
    front_init();
    radio_init();
    download_init();
    steps_init(&s.steps);
    s.view.steps = &s.steps;
    s.view.message = s.message;
    s.view.radio_name = "OpenOPC-Trio";
    s.view.card_free_gb = NAN;
    begin_finder();
}

static void begin_result(void)
{
    results_clear(&s.now);
    s.begun_ms = s.averaged_ms = board_ms();
    s.live_from = gate_live(&s.gate);
    s.open_from = s.gate.opened;
    s.flow_ms = s.flow_sum = s.speed_sum = 0;
}

void counter_restart(void)
{
    s.restarts++;
    s.missed = 0;
    begin_finder();
    begin_result(); /* the one begun is lost */
}

void counter_block(uint64_t taken, bool counts)
{
    gate_block(&s.gate, taken - BLOCK, counts);
    finder_search(&s.find, taken);
}

/* ---- text ---- */

/* To the computer and the card. False if neither took it. */
static bool send_report(void)
{
    bool sent = report_send(&rep);
    if (!rep.full)
        radio_write(rep.text, rep.len + 2);
    return (!rep.full && card_queue(rep.text, rep.len + 2)) || sent;
}

static void stamp(const char *type)
{
    uint32_t t = clock_now();
    report_begin(&rep, type);
    report_num(&rep, "unix_s", t ? (double)t : NAN, 0);
}

static void report_utc(void)
{
    if (clock_now()) {
        date_t d = date_from_unix(clock_now());
        char utc[40];
        snprintf(utc, sizeof utc, "%04d-%02d-%02dT%02d:%02d:%02dZ", d.year, d.month, d.day, d.hour, d.minute, d.second);
        report_text(&rep, "utc", utc);
    } else {
        report_text(&rep, "utc", "");
    }
}

static void event(const char *what, const char *message)
{
    stamp("event");
    report_text(&rep, "what", what);
    report_text(&rep, "message", message);
    send_report();
}

/* ---- results ---- */

/* Size of the smallest particles that are found in the present noise */
static float smallest_um(void)
{
    const instrument *ins = s.find.ins;
    float want = logf(FIND_AT * s.find.found_noise);
    int i = 1;
    while (i < ins->steps - 1 && ins->small_log[i] < want)
        i++;
    float part = (want - ins->small_log[i - 1]) / (ins->small_log[i] - ins->small_log[i - 1]);
    part = part < 0 ? 0 : part > 1 ? 1 : part;
    return ins->small_um[i - 1] + part * (ins->small_um[i] - ins->small_um[i - 1]);
}

/* The highest steady level of the plain sensors, and that of the violet one, as
 * shares of their range */
static void steady_light(float *plain, float *violet)
{
    float most = 0;
    for (int c = 0; c < VIOLET; c++)
        most = fmaxf(most, s.find.base[c]);
    *plain = most / (float)s.find.ins->limit;
    *violet = s.find.base[VIOLET] / (float)s.find.ins->limit;
}

/* The flow and the speed, averaged over the time of a result */
static void average(void)
{
    uint32_t now = board_ms(), ms = now - s.averaged_ms;
    s.averaged_ms = now;
    if (isfinite(s.air.sample_cm3_s) && isfinite(s.air.speed)) {
        s.flow_ms += ms;
        s.flow_sum += (double)ms * (double)s.air.sample_cm3_s;
        s.speed_sum += (double)ms * (double)s.air.speed;
    }
}

static void warnings(float live, float small, float plain, float violet)
{
    static const struct { uint32_t flag; const char *text; } t[] = {
        {AIR_NOT_CALIBRATED, "not calibrated"},
        {AIR_SPEED_FAR, "air speed far off: no flight times, doubtful counts"},
        {AIR_SPEED_OFF, "air speed off target"},
        {AIR_NO_PRESSURE, "nozzle pressure sensor not answering"},
        {AIR_NO_FLOW, "sample flow unknown"},
        {AIR_NO_WEATHER, "air pressure assumed"},
        {AIR_NO_OUTSIDE, "outside sensor not answering: no humidity, and the temperature is that inside the box"},
        {AIR_NO_PUMP_TEMP, "pump temperature unknown"},
        {AIR_BATTERY_LOW, "battery low"},
        {AIR_PUMP_HIGH, "pump near full speed: filters are filling up"},
        {AIR_LIGHT_ODD, "laser light far from the stored value"},
        {AIR_LIGHT_UNKNOWN, "no stored value for the laser light"},
        {AIR_VIOLET_OFF, "supply of the violet sensor not right"},
        {AIR_CLOCK_UNSET, "clock not set"},
    };
    report_words(&rep, "warnings");
    for (unsigned i = 0; i < sizeof t / sizeof *t; i++)
        if (s.air.flags & t[i].flag)
            report_word(&rep, t[i].text);
    if (live < LIVE_LOW)
        report_word(&rep, "so many particles that some of the time was left out");
    if (small > SMALLEST_OK)
        report_word(&rep, "too noisy: smallest particles are missed");
    if (plain > 0.5f || violet > 0.5f)
        report_word(&rep, "much stray light");
    report_words_end(&rep);
}

static void send_result(void)
{
    const results_t *r = &s.now;
    float edge[CLASSES + 1], per_cm3[CLASSES], count[CLASSES], plain, violet;
    average();
    float seconds = (float)(s.averaged_ms - s.begun_ms) / 1000;
    uint32_t opened = s.gate.opened - s.open_from, looked = gate_live(&s.gate) - s.live_from;
    float live_s = (float)looked * BLOCK / SAMPLE_HZ;
    float share = opened ? (float)looked / (float)opened : 1;
    float flow = s.flow_ms > 0 ? (float)(s.flow_sum / s.flow_ms) : NAN;
    float cm3 = live_s * flow;
    if (!(cm3 > 0)) /* nothing counted, or no flow: concentrations are unknown */
        cm3 = NAN;
    for (int i = 0; i <= CLASSES; i++)
        edge[i] = results_edge(i);
    for (int i = 0; i < CLASSES; i++) {
        count[i] = (float)r->count[i];
        per_cm3[i] = count[i] / cm3;
    }
    uint32_t total = results_total(r), in_range = total - r->below;
    float found_density = results_density(r);
    float density = isfinite(found_density) ? found_density : s.air.density;
    mass_t mass = results_mass(r, density, cm3), hour;

    stamp("result");
    report_utc();
    report_num(&rep, "seconds", (double)seconds, 2);
    report_num(&rep, "counted_s", (double)live_s, 3);
    report_num(&rep, "looked_at", (double)share, 4);
    report_num(&rep, "per_cm3", (double)((float)in_range / cm3), 3);
    report_num(&rep, "per_cm3_error", (double)(sqrtf((float)in_range) / cm3), 3);
    report_list(&rep, "edges_um", edge, CLASSES + 1, 3);
    report_list(&rep, "bins_per_cm3", per_cm3, CLASSES, 3);
    report_list(&rep, "bin_counts", count, CLASSES, 0);
    report_num(&rep, "below", r->below, 0);
    report_num(&rep, "above", r->above, 0);
    report_num(&rep, "timed", r->timed, 0);
    report_num(&rep, "unclear", r->unclear, 0);
    report_num(&rep, "damaged", r->damaged, 0);
    report_num(&rep, "rough", r->rough, 0);
    report_num(&rep, "not_round", r->shaped ? (double)r->odd / r->shaped : (double)NAN, 3);
    report_num(&rep, "density", (double)found_density, 2);
    report_num(&rep, "density_used", (double)density, 2);
    report_num(&rep, "pm1", (double)(mass.pm1 / cm3), 2);
    report_num(&rep, "pm2_5", (double)(mass.pm2_5 / cm3), 2);
    report_num(&rep, "pm10", (double)(mass.pm10 / cm3), 2);
    report_num(&rep, "pm10_error", (double)mass_error(&mass), 2);
    if (isfinite(cm3))
        hour_add(&s.hour, &mass, seconds);
    float hour_s = hour_sum(&s.hour, &hour);
    report_num(&rep, "pm2_5_hour", (double)(hour.pm2_5 / hour.cm3), 2);
    report_num(&rep, "pm10_hour", (double)(hour.pm10 / hour.cm3), 2);
    report_num(&rep, "hour_minutes", (double)hour_s / 60, 1);
    report_num(&rep, "flow_cm3_s", (double)flow, 3);
    report_num(&rep, "speed", s.flow_ms > 0 ? s.speed_sum / s.flow_ms : (double)NAN, 4);
    report_num(&rep, "air_c", (double)s.air.temp_c, 1);
    report_num(&rep, "pressure_hpa", (double)s.air.pressure_pa / 100, 1);
    report_num(&rep, "humidity", (double)s.air.humidity, 0);
    report_num(&rep, "inside_c", (double)s.air.inside_c, 1);
    report_num(&rep, "battery_percent", (double)s.air.battery, 0);
    report_list(&rep, "laser_ma", s.air.laser_ma, 3, 1);
    report_list(&rep, "light", s.air.light, 3, 3);
    steady_light(&plain, &violet);
    report_num(&rep, "stray", (double)plain, 3);
    report_num(&rep, "stray_violet", (double)violet, 3);
    float small = smallest_um();
    report_num(&rep, "smallest_um", (double)small, 3);
    report_num(&rep, "raw_kept", raw_kept(), 0);
    report_num(&rep, "raw_lost", raw_lost(), 0);
    report_num(&rep, "results_lost", s.results_lost, 0);
    warnings(share, small, plain, violet);
    s.results_lost += !send_report();

    s.view.result = true;
    s.view.per_cm3 = (float)in_range / cm3;
    s.view.pm1 = mass.pm1 / cm3;
    s.view.pm2_5 = mass.pm2_5 / cm3;
    s.view.pm10 = mass.pm10 / cm3;
    memcpy(s.view.bins, per_cm3, sizeof per_cm3);
}

static void command(const char *text);

static void send_status(void)
{
    stamp("counter");
    report_num(&rep, "samples", (double)s.find.n, 0);
    report_list(&rep, "level", s.find.base, SENSORS, 1);
    report_list(&rep, "noise", s.find.noise, SENSORS, 2);
    report_num(&rep, "smallest_um", (double)smallest_um(), 3);
    report_num(&rep, "missed", s.find.missed + s.find.late, 0);
    report_num(&rep, "restarts", s.restarts, 0);
    report_num(&rep, "link_errors", s.link.bad, 0);
    report_text(&rep, "card", card_state_text(card_state()));
    report_num(&rep, "card_file", card_file_number(), 0);
    report_num(&rep, "raw_kept", raw_kept(), 0);
    report_num(&rep, "raw_lost", raw_lost(), 0);
    report_send(&rep);
}

/* ---- guided calibration ---- */

static void end_run(void)
{
    spheres_result_t *r = &s.steps.result;
    s.steps.run = RUN_RESULT;
    s.steps.stored = false;
    use_calibration();
    spheres_end(r);
    stamp("calibration");
    report_utc();
    report_num(&rep, "spheres_um", (double)trio_spheres.um[s.steps.size], 2);
    report_num(&rep, "seen", r->seen, 0);
    report_num(&rep, "spheres", r->kept, 0);
    report_text(&rep, "message", r->wrong ? r->wrong : r->like_um > 0 ? "spheres of another size" : "");
    if (!r->wrong) {
        report_list(&rep, "found_um", r->um, COLOURS, 3);
        report_list(&rep, "flight_ratio", r->late, 2, 4);
        report_list(&rep, "gap", r->next.gap, 2, 4);
        report_list(&rep, "gain_green", r->next.gain[GREEN], SENSORS, 3);
        report_list(&rep, "gain_red", r->next.gain[RED], SENSORS, 3);
        report_list(&rep, "gain_violet", r->next.gain[BLUE], SENSORS, 3);
    }
    report_bool(&rep, "passed", !r->wrong && r->passed);
    send_report();
}

static void send_calibration(uint32_t done)
{
    static uint8_t packet[sizeof(link_calibration_t) + LINK_EXTRA];
    link_calibration_t c = done == DONE_SPHERES ? s.steps.result.next : s.cal;
    c.version = LINK_VERSION;
    c.done = done;
    board_send(packet, link_pack(packet, LINK_CALIBRATION, &c, sizeof c));
}

static void poll_spheres(void)
{
    uint32_t now = board_ms(), ms = now - s.run_ms;
    if (s.steps.run == RUN_WAIT) {
        if (s.measuring) {
            s.steps.run = RUN_ON;
            s.steps.progress = 0;
            s.run_ms = now;
            spheres_begin(s.steps.size, &s.cal);
            use_calibration();
        } else if (ms > REFUSED_MS && !(s.air.state & STATE_BUSY)) {
            s.steps.run = RUN_PICK; /* no start */
        }
        return;
    }
    if (s.steps.run != RUN_ON)
        return;
    if (!s.measuring) { /* stopped by hand or by a fault */
        s.steps.run = RUN_PICK;
        use_calibration();
        return;
    }
    s.steps.progress = fmaxf((float)ms / SPHERES_MS, (float)spheres_seen() / SPHERES_ENOUGH);
    if (s.steps.progress < 1)
        return;
    end_run();
    command("stop");
    if (!s.steps.result.wrong && s.steps.result.passed && s.steps.guide.done & DONE_SPHERES)
        send_calibration(DONE_CHECKED);
}

/* ---- link and computer ---- */

static void take_air(const link_air_t *a)
{
    average();
    bool was = s.measuring;
    s.air = *a;
    s.air_ms = board_ms();
    s.heard = true;
    s.closed = false; /* the supply is back */
    if (s.silent) {
        s.silent = false;
        event("link", "the control processor answers again");
    }
    if (a->speed > 0.5f && a->speed < 1.5f)
        s.find.speed = a->speed;
    s.measuring = a->measuring != 0;
    if (s.measuring && !was) {
        hour_clear(&s.hour);
        begin_result();
        s.view.result = false;
    }
}

/* Keep the words of a fault or a refusal for the screen */
static void take_line(const char *t)
{
    bool refused = strstr(t, "\"type\":\"error\"") != NULL;
    if (!refused && !strstr(t, "\"what\":\"stopped\"") && !strstr(t, "\"what\":\"lasers off\""))
        return;
    const char *m = strstr(t, "\"message\":\"");
    if (!m || m[11] == '"')
        return;
    m += 11;
    size_t n = strcspn(m, "\"");
    n = n < sizeof s.message ? n : sizeof s.message - 1;
    memcpy(s.message, m, n);
    s.message[n] = 0;
    s.view.refused = refused;
    s.refused_ms = board_ms();
}

void counter_link_byte(uint8_t b)
{
    link_air_t a;
    link_guide_t g;
    link_calibration_t c;
    switch (link_feed(&s.link, b)) {
    case LINK_AIR:
        if (link_struct(&s.link, &a, sizeof a))
            take_air(&a);
        break;
    case LINK_GUIDE:
        if (link_struct(&s.link, &g, sizeof g) && steps_heard(&s.steps, &g))
            front_show(PAGE_CALIBRATE);
        break;
    case LINK_CALIBRATION:
        if (link_struct(&s.link, &c, sizeof c) && link_calibration_ok(&c) && memcmp(&c, &s.cal, sizeof c)) {
            s.cal = c;
            use_calibration();
        }
        break;
    case LINK_LINE:
        board_write((const char *)s.link.data, s.link.length);
        radio_write((const char *)s.link.data, s.link.length);
        if (strncmp((const char *)s.link.data, "{\"type\":\"status\"", 16)) /* a page on the radio asks for it every 5 s */
            card_queue((const char *)s.link.data, s.link.length);
        take_line((const char *)s.link.data);
        break;
    case LINK_CLOSE:
        s.close = true;
        break;
    default:
        break;
    }
}

static void command(const char *text)
{
    static uint8_t packet[sizeof s.host + LINK_EXTRA];
    board_send(packet, link_pack(packet, LINK_COMMAND, text, (int)strlen(text)));
}

/* The password stays here: it is not sent to the control processor or the card. */
static const char *wireless(uint32_t n)
{
    char t[sizeof s.host + 1];
    memcpy(t, s.host, n);
    t[n] = 0;
    bool load = !strcmp(t, "wireless load");
    if (load) {
        command("stop");
        card_flush();
    }
    const char *wrong = radio_command(load ? "wireless off" : t);
    if (!wrong)
        board_write("{\"type\":\"ok\",\"message\":\"\"}\n", 27);
    if (load)
        board_radio_load();
    return wrong;
}

void counter_radio_byte(char b)
{
    const char *line = radio_byte(b);
    if (line && s.heard && !s.silent)
        command(line);
}

void counter_host_byte(char b)
{
    static uint8_t packet[sizeof s.host + LINK_EXTRA];
    if (b != '\n' && b != '\r') {
        if (s.host_n < sizeof s.host)
            s.host[s.host_n] = b;
        s.host_n++;
        return;
    }
    uint32_t n = s.host_n;
    s.host_n = 0;
    if (!n)
        return;
    const char *wrong = NULL;
    if (n > sizeof s.host)
        wrong = "line too long";
    else if (n >= 8 && !memcmp(s.host, "wireless", 8))
        wrong = wireless(n);
    else if (n == 13 && !memcmp(s.host, "store program", 13)) {
        command("stop");
        s.store = true;
    }
    else if (s.silent || !s.heard)
        wrong = "the control processor does not answer";
    else if (!board_send(packet, link_pack(packet, LINK_COMMAND, s.host, (int)n)))
        wrong = "busy, try again";
    if (n == 6 && !memcmp(s.host, "status", 6))
        send_status();
    if (wrong) {
        report_begin(&rep, "error");
        report_text(&rep, "message", wrong);
        report_send(&rep);
    }
}

/* ---- main loop ---- */

/* In very dense air there is no time for all particles. Then leave out a whole
 * stretch of time, and don't count that time either. Leaving out single
 * particles would make the air look cleaner than it is. */
static void leave_out(void)
{
    finder *f = &s.find;
    uint32_t put = __atomic_load_n(&f->put, __ATOMIC_ACQUIRE), got = f->got;
    if (put == got)
        return;
    const stretch *first = &f->waiting[got % WAITING], *last = &f->waiting[(put - 1) % WAITING];
    uint32_t newest = __atomic_load_n(&f->newest, __ATOMIC_ACQUIRE), missed = f->missed + f->late;
    uint64_t to = last->count_to;
    if (missed != s.missed) { /* some did not even fit in the row */
        s.missed = missed;
        to += newest - (uint32_t)to;
    } else if (put - got < NEARLY_FULL && newest - (uint32_t)first->from < TOO_OLD)
        return;
    gate_lose(&s.gate, first->count_from, to);
    __atomic_store_n(&f->got, put, __ATOMIC_RELEASE);
}

/* The work that can't wait, not even for the memory card */
static void urgent(void)
{
    if (s.looking) /* it called itself */
        return;
    s.looking = true;
    for (int i = 0; i < 4; i++) {
        leave_out();
        if (!finder_look(&s.find))
            break;
    }
    s.looking = false;
    uint32_t now = board_ms();
    if (now - s.sensors_ms >= SENSORS_MS) {
        static uint8_t packet[sizeof(link_sensors_t) + LINK_EXTRA];
        link_sensors_t m = {.version = LINK_VERSION, .samples = (uint32_t)s.find.n};
        s.sensors_ms = now;
        steady_light(&m.stray, &m.violet);
        board_send(packet, link_pack(packet, LINK_SENSORS, &m, sizeof m));
    }
    board_receive();
    if (s.heard && !s.silent && now - s.air_ms > SILENT_MS) {
        s.silent = true;
        s.measuring = false;
        event("link", "the control processor stopped answering");
    }
}

/* Called while the memory card is busy */
void card_wait(void) { urgent(); }

static void refuse(const char *why)
{
    snprintf(s.message, sizeof s.message, "%s", why);
    s.view.refused = true;
    s.refused_ms = board_ms();
}

static void poll_front(void)
{
    uint32_t now = board_ms();
    view_t *v = &s.view;
    v->heard = s.heard && !s.silent;
    v->radio = radio_state();
    v->air = s.air;
    bool changed = v->card != card_state();
    v->card = card_state();
    v->card_file = card_file_number();
    if (changed || now - s.free_ms >= FREE_MS) {
        s.free_ms = now;
        v->card_free_gb = raw_free_gb();
    }
    uint32_t t = clock_now();
    v->clock_set = t != 0;
    v->clock = date_from_unix(t);
    if (now - s.refused_ms > REFUSED_MS)
        v->refused = false;
    front_t f = front_poll(v, urgent);
    if (f.command)
        command(f.command);
    if (f.command && !strcmp(f.command, "start") && front_page() == PAGE_CALIBRATE) {
        s.steps.run = RUN_WAIT;
        s.run_ms = now;
    }
    if (f.store)
        send_calibration(DONE_SPHERES);
    if (f.no_press)
        refuse("The press was not taken. Close the cover and try again.");
    const char *wrong = f.wireless ? radio_switch() : NULL;
    if (wrong)
        refuse(wrong);
}

void counter_poll(void)
{
    urgent();
    if (s.store) {
        const char *wrong = board_store_program();
        s.store = false;
        event("program", wrong ? wrong : "stored, starts by itself from now on");
    }
    poll_front();
    poll_spheres();
    if (s.measuring && (float)(board_ms() - s.begun_ms) >= s.air.interval_s * 1000) {
        send_result();
        begin_result();
    }
    if (s.close) {
        s.close = false;
        s.closed = true;
        raw_flush();
        card_flush();
    }
    if (!s.closed) {
        card_poll();
        raw_poll();
        download_poll();
    }
    board_leds(s.measuring, s.silent || card_state() == CARD_FAULT);
}

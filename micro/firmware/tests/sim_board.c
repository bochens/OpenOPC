#include "sim_board.h"
#include "air.h"
#include "card.h"
#include "instrument.h"
#include "sdcard.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define QUEUE 8192
#define PI 3.14159265358979

sim_t sim;
char sim_log[1 << 20];
static int log_len, port_bytes[2];
void (*sim_hook)(void);
void (*sim_in_card_wait)(void);
uint32_t sim_clock;
static int block_us;
static int ports = PORT_ALL;

uint32_t board_ms(void) { return sim.ms; }
uint32_t board_lock(void) { return 0; }
void board_unlock(uint32_t k) { (void)k; }
void board_laser_kill(void) { sim.enable = sim.set_connected = false; }
void board_light(bool on) { sim.lamp = on; }
float board_read_5v(void) { return sim.supply_v; }
void board_fan(bool on) { sim.fan_on = on; }
bool board_power_up(void) { return sim.power_up; }

bool board_clock_read(date_t *d)
{
    if (!sim.crystal || !sim_clock)
        return false;
    *d = date_from_unix(sim_clock);
    return true;
}

bool board_clock_write(const date_t *d)
{
    if (sim.crystal)
        sim_clock = unix_from_date(d);
    return sim.crystal;
}

float board_read_jp1_v(void)
{
    return (sim.jp1 ? 0 : sim.filter_v * 820 / 1552) + sim.jp1_error;
}

bool board_read_pressure(uint8_t raw[6])
{
    int32_t c = (int32_t)lround(sim.board_c * 65536.0);
    uint32_t p = 84530 * 64;
    for (int i = 0; i < 3; i++) {
        raw[i] = (uint8_t)(c >> 8 * i);
        raw[3 + i] = (uint8_t)(p >> 8 * i);
    }
    return sim.air_sensor;
}

float board_read_thermistor(void)
{
    double c = sim.air_c + 0.13 / 1.13 * (sim.board_c - sim.air_c);
    return sim.thermistor ? (float)(1 / (1 + exp(4075 * (1 / (c + 273.15) - 1 / 298.15)))) : 0.001f;
}

/* ---- serial and USB ---- */

void board_port(int p) { ports = p; }

int board_write_room(void)
{
    int room = QUEUE;
    if (!(ports & sim.listening))
        return -1;
    for (int i = 0; i < 2; i++)
        if (ports & sim.listening & (1 << i) && sim.rate[i] && QUEUE - sim.queue[i] < room)
            room = QUEUE - sim.queue[i];
    return room;
}

bool board_write(const char *t, int len)
{
    bool all = true, any = ports & PORT_CARD && card_queue(t, len);
    bool heard = false;
    for (int i = 0; i < 2; i++) {
        if (!(ports & sim.listening & (1 << i)))
            continue;
        if (len > QUEUE - (sim.rate[i] ? sim.queue[i] : 0)) {
            all = false;
            continue;
        }
        sim.queue[i] += sim.rate[i] ? len : 0;
        port_bytes[i] += len;
        any = heard = true;
    }
    if (!heard)
        return any && all;
    if (log_len + len >= (int)sizeof sim_log) {
        /* keep the newest half */
        memmove(sim_log, sim_log + log_len / 2, (size_t)(log_len - log_len / 2));
        log_len -= log_len / 2;
    }
    memcpy(sim_log + log_len, t, (size_t)len);
    log_len += len;
    sim_log[log_len] = 0;
    return all;
}

int sim_bytes(int port) { return port_bytes[port == PORT_USB]; }

/* ---- flash ---- */

bool board_cover_needed(void) { return cover_log_needed(sim.cover_log); }

bool board_store_cover_needed(bool needed)
{
    int i = cover_log_next(sim.cover_log);
    uint32_t w = needed ? COVER_NEEDED : COVER_FINE;
    sim.lit_store |= sim.mw > 0 || sim.enable;
    sim.cover_stores++;
    if (sim.flash_trouble == 1)
        return false;
    if (i == COVER_RECORDS) {
        memset(sim.cover_log, 0xFF, sizeof sim.cover_log);
        i = 0;
    }
    sim.cover_log[i][0] = w;
    sim.cover_log[i][1] = sim.flash_trouble == 2 ? 0xFFFFFFFF : w;
    return sim.flash_trouble == 0;
}

const void *board_stored_config(void) { return sim.flash; }
bool board_store_config(const void *d, uint32_t n)
{
    sim.lit_store |= sim.mw > 0 || sim.enable;
    memset(sim.flash, 0xFF, sizeof sim.flash);
    memcpy(sim.flash, d, n);
    sim.stores++;
    return true;
}

/* ---- helpers for tests ---- */

void sim_clear(void) { log_len = port_bytes[0] = port_bytes[1] = 0; sim_log[0] = 0; }
bool sim_saw(const char *t) { return strstr(sim_log, t) != NULL; }

double sim_value(const char *name)
{
    char key[64];
    snprintf(key, sizeof key, "\"%s\":", name);
    char *p = sim_log, *last = NULL;
    while ((p = strstr(p, key)))
        last = p += strlen(key);
    return last && strncmp(last, "null", 4) ? atof(last) : NAN;
}

void sim_command_from(const char *t, int port)
{
    char line[COMMAND_MAX];
    snprintf(line, sizeof line, "%s", t);
    instrument_command(line, port);
}

void sim_command(const char *t) { sim_command_from(t, PORT_USB); }

void sim_blank(void)
{
    memset(sim.flash, 0xFF, sizeof sim.flash);
    memset(sim.cover_log, 0xFF, sizeof sim.cover_log);
}

/* ---- light and air ---- */

static uint64_t rng = 1;
double sim_random(void)
{
    rng ^= rng << 13;
    rng ^= rng >> 7;
    rng ^= rng << 17;
    return ((double)(rng >> 11) + 0.5) / 9007199254740992.0;
}

#define NOISE_N (1 << 18)
static float noise[NOISE_N];

typedef struct { double t, sigma, na; } signal_t;
static signal_t flying[128];
static int n_flying;
static double sample, next_one, hi_low_v; /* hi_low_v: how far SIG_HI has sunk */

static void add_scatter(double t)
{
    double um = sim.um > 0 ? sim.um : 0.25 * pow(sim_random(), -1 / 2.5);
    if (sim.largest_um > 0 && um > sim.largest_um)
        um = sim.largest_um;
    if (n_flying == 128)
        return;
    /* the air is slower near the sides of the stream: 1.0 to 3.8 m/s, and
     * more particles cross where it is fast */
    double v;
    do
        v = 1.0 + 2.8 * pow(sim_random(), 0.55);
    while (sim_random() * 3.8 > v);
    double y = (sim_random() - 0.5) * 0.96; /* mm from the middle of the light */
    signal_t *f = &flying[n_flying++];
    f->t = t;
    f->sigma = 27 / 4.0 / (v * sim.wind);
    /* a particle thicker than the light keeps it lit for longer, and the
     * sensor board makes every scatter signal a little longer */
    f->sigma = sqrt(f->sigma * f->sigma + pow(um / (v * sim.wind), 2) / 12 + 2.25);
    f->na = sim.mw / 8.5 * sizing_response_na(sim.kind, (float)um) * exp(-2 * y * y / 1.69) / 0.916;
}

static uint16_t counts(double v, double noise_v, int i)
{
    double c = (v + sim.noise * noise_v * noise[i & (NOISE_N - 1)]) / 3.3 * 4095;
    return (uint16_t)lround(c < 0 ? 0 : c > 4095 ? 4095 : c);
}

void sim_signal(uint16_t *hi, uint16_t *lo, uint16_t *big, int count)
{
    double rate = sim.per_cm3 * AIR_CM3_S * sim.speed * sim.wind / 1e6; /* per sample */
    double stray = sim.stray_na * sim.mw / 7.5;
    int a = (int)(sim_random() * NOISE_N), b = (int)(sim_random() * NOISE_N), c = (int)(sim_random() * NOISE_N);
    if (noise[0] == 0)
        for (int i = 0; i < NOISE_N; i++)
            noise[i] = (float)(sqrt(-2 * log(sim_random())) * cos(2 * PI * sim_random()));
    if (next_one < sample)
        next_one = sample + 60;
    for (int i = 0; i < count; i++, sample++) {
        while (rate > 0 && next_one < sample + 60) {
            add_scatter(next_one);
            next_one += -log(sim_random()) / rate;
        }
        double na = 0;
        for (int k = 0; k < n_flying; k++) {
            double x = (sample - flying[k].t) / flying[k].sigma;
            if (x > 8)
                flying[k--] = flying[--n_flying];
            else if (x > -8)
                na += flying[k].na * exp(-0.5 * x * x);
        }
        /* a strong scatter signal leaves SIG_HI low for some 10 ms */
        if (na > 600 && hi_low_v < 0.005)
            hi_low_v = 0.005;
        hi_low_v *= 0.9999;
        hi[i] = counts(fmin(3.25, 0.30 + 0.0136 * na - hi_low_v), 0.0015, a + i);
        lo[i] = counts(fmax(0.70, 1.65 - 0.00086 * na - 0.001 * stray), 0.0007, b + i);
        big[i] = counts(fmax(0.05, 3.0 - 0.000035 * na), 0.00075, c + i);
    }
}

void sim_reset(uint64_t seed)
{
    sim_t was = sim;
    memset(&sim, 0, sizeof sim);
    memcpy(sim.cover_log, was.cover_log, sizeof sim.cover_log);
    memcpy(sim.flash, was.flash, sizeof sim.flash);
    rng = 0x9E3779B97F4A7C15ull * (seed + 1);
    sample = next_one = hi_low_v = 0;
    n_flying = 0;
    sim.loop = sim.trap = sim.front = sim.rear = sim.jp1 = sim.crystal = true;
    sim.laser_c = 25;
    sim.threshold_25 = 11;
    sim.mw_per_ma = 0.75f;
    sim.glow_mw_per_ma = 0.01f;
    sim.trap_v_per_mw = 0.033f;
    sim.current_error = sim.imon_error = 1;
    sim.ok_line = sim.mid_line = sim.loop_line = -1;
    sim.stray_na = 20;
    sim.supply_v = 5.02f;
    sim.fan_turns = sim.air_sensor = sim.thermistor = sim.power_up = true;
    sim.air_c = 23;
    sim.board_c = 31;
    sim.wind = 1;
    sim.kind = PARTICLES_AIR;
    sim.noise = 1;
    sim.listening = PORT_SERIAL | PORT_USB;
    block_us = 0;
    sim_card_plug();
    sim_clear();
    instrument_init();
}

/* ---- one millisecond ---- */

static bool stuck(int line, bool level) { return line < 0 ? level : line; }

static void laser_circuit(void)
{
    bool arm = sim.enable && sim.loop && sim.trap && sim.front && sim.rear;
    if (sim.arm && !arm) { /* COVER_OK falls: the interrupt drops LASER_EN */
        bool loop = sim.enable && !stuck(sim.loop_line, sim.loop);
        board_laser_kill();
        instrument_cover_interrupt(loop);
    }
    sim.arm = arm;
    /* the clamp Q2 holds the setting at zero while the line is low */
    float aim = arm && sim.set_connected ? fmaxf(0.2f, sim.set_v) / 3 : 0;
    sim.filter_v = arm ? sim.filter_v + (aim - sim.filter_v) / 31 : 0;
    float ohm = sim.jp1 ? 732 : 1552;
    float ma = sim.filter_v / ohm * 100 / 4.3f * 1000 * sim.current_error + sim.leak_ma;
    if (sim.load == LOAD_NOTHING)
        ma = 0;
    sim.current_ma = fminf(ma, 45);
    /* the threshold grows by a factor of e in 90 degrees, as is usual */
    float th = sim.threshold_25 * expf((sim.laser_c - 25) / 90);
    float glow = sim.glow_mw_per_ma * fminf(sim.current_ma, th);
    sim.mw = sim.load == LOAD_LASER && sim.current_ma > 0.01f
                 ? glow + fmaxf(0, sim.current_ma - th) * sim.mw_per_ma : 0;
    sim.light_ms += sim.mw > 0.3f;
}

static void read_pins(laser_in_t *in)
{
    /* before the rear switch: driven through trap and front, else pulled up,
     * unless the rear switch leads to the pull-down */
    bool mid = sim.loop && sim.trap && sim.front ? sim.enable : !sim.rear;
    /* after the loop. Open on both sides, the pin floats. */
    bool loop = sim.loop ? sim.enable : !sim.trap || !sim.front ? sim_random() < 0.5 : !sim.rear;
    float r = 10 * expf(3435 * (1 / (sim.laser_c + 273.15f) - 1 / 298.15f));
    float ratio = sim.load != LOAD_LASER ? 0.999f : r / (r + 10);
    /* the converter's own noise, about 0.7 steps */
    float pin_noise = (float)(1.2 * (sim_random() + sim_random() + sim_random() + sim_random() - 2));
    *in = (laser_in_t){
        .cover_ok = stuck(sim.ok_line, sim.arm),
        .cover_mid = stuck(sim.mid_line, mid),
        .loop_ok = stuck(sim.loop_line, loop),
        .current_ma = sim.current_ma * sim.imon_error + 0.03f,
        .temp_ratio = sim.ntc_ratio > 0 ? sim.ntc_ratio : ratio,
        .monitor_v = fminf(3.3f, fmaxf(0, roundf((sim.mw * sim.trap_v_per_mw + 0.004f) * 1241 + pin_noise)) / 1241),
    };
}

static void step_ms(void)
{
    laser_in_t in;
    laser_out_t out;
    sim.ms++;
    sim_clock += sim_clock && sim.ms % 1000 == 0;
    for (int i = 0; i < 2; i++)
        sim.queue[i] = sim.queue[i] > sim.rate[i] ? sim.queue[i] - sim.rate[i] : 0;
    laser_circuit();
    read_pins(&in);
    sim.speed += ((sim.fan_on && sim.fan_turns ? 1 : 0.01f) - sim.speed) / 300;

    block_us += 1000;
    while (block_us >= CAPTURE_BLOCK && !sim.samples_stop) {
        static uint16_t hi[CAPTURE_BLOCK], lo[CAPTURE_BLOCK], big[CAPTURE_BLOCK];
        /* a constant level says as much with a tenth of the blocks */
        block_us -= CAPTURE_BLOCK * (sim.quiet_signal ? 10 : 1);
        if (sim.quiet_signal) {
            double l = (1.65 - 0.001 * (double)sim.stray_na * (double)sim.mw / 7.5) / 3.3 * 4095;
            for (int i = 0; i < CAPTURE_BLOCK; i++) {
                hi[i] = (uint16_t)(371 + (i & 3));
                lo[i] = (uint16_t)fmax(868, l + (i & 1));
                big[i] = 3722;
            }
        } else {
            sim_signal(hi, lo, big, CAPTURE_BLOCK);
        }
        instrument_samples(hi, lo, big);
    }
    instrument_ms(&in, &out);
    sim.enable = out.enable;
    sim.set_connected = out.set_connected;
    sim.set_v = out.set_v;
    if (sim_hook)
        sim_hook();
}

/* Time goes on while the main loop waits for the card. */
void card_wait(void)
{
    step_ms();
    if (sim_in_card_wait)
        sim_in_card_wait();
    instrument_drain();
}

void sim_run(int ms)
{
    for (uint32_t end = sim.ms + (uint32_t)ms; (int32_t)(end - sim.ms) > 0;) {
        step_ms();
        instrument_poll();
    }
}

void sim_lift_cover(void)
{
    sim.front = sim.rear = false;
    sim_run(300);
    sim.front = sim.rear = true;
    sim_run(200);
}

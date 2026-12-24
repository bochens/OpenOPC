#include "sim.h"
#include "card.h"
#include "counter_board.h"
#include "diskio.h"
#include "ff.h"
#include "sdcard.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define AHEAD 1024             /* samples being put together */
#define BLOCK 64
#define PI 3.14159265358979

sim_t sim;
char sim_log[1 << 20];
static size_t log_n;
static uint64_t rng, taken;
static double next_particle;
static float light[SENSORS][AHEAD];
static uint8_t from_control[1 << 16];
static uint32_t from_in, from_out;
static link_t to_control;
static uint32_t last_air_ms;

/* ---- the card ---- */

static uint8_t **disk;
static uint32_t disk_n;

DSTATUS disk_initialize(BYTE d) { (void)d; return sim.card_blocks ? 0 : STA_NOINIT; }
DSTATUS disk_status(BYTE d) { return disk_initialize(d); }

DRESULT disk_read(BYTE d, BYTE *to, LBA_t at, UINT n)
{
    (void)d;
    for (UINT i = 0; i < n; i++, at++, to += 512) {
        if (at >= disk_n || !sim.card_blocks)
            return RES_ERROR;
        if (disk[at])
            memcpy(to, disk[at], 512);
        else
            memset(to, 0, 512);
    }
    return RES_OK;
}

static void pass(double seconds);

DRESULT disk_write(BYTE d, const BYTE *from, LBA_t at, UINT n)
{
    (void)d;
    for (UINT i = 0; i < n; i++, at++, from += 512) {
        if (at >= disk_n || !sim.card_blocks)
            return RES_ERROR;
        if (!disk[at])
            disk[at] = malloc(512);
        memcpy(disk[at], from, 512);
    }
    pass(sim.card_wait_ms * 1e-3); /* the card is busy, the converters go on */
    return RES_OK;
}

DRESULT disk_ioctl(BYTE d, BYTE what, void *to)
{
    (void)d;
    if (what == GET_SECTOR_COUNT)
        *(LBA_t *)to = disk_n;
    else if (what == GET_BLOCK_SIZE)
        *(DWORD *)to = 1;
    return RES_OK;
}

static void format(void)
{
    static uint8_t work[4096];
    static FATFS fs;
    MKFS_PARM how = {FM_FAT32, 1, 0, 0, 32768};
    if (disk)
        for (uint32_t i = 0; i < disk_n; i++)
            free(disk[i]);
    free(disk);
    disk_n = sim.card_blocks;
    disk = calloc(disk_n + 1, sizeof *disk);
    int slow = sim.card_wait_ms;
    sim.card_wait_ms = 0;
    if (disk_n && f_mkfs("", &how, work, sizeof work) != FR_OK)
        printf("the card could not be formatted\n");
    f_mount(&fs, "", 0);
    f_mount(NULL, "", 0);
    sim.card_wait_ms = slow;
}

long sim_file(const char *name, void *to, unsigned most)
{
    FIL f;
    UINT n = 0;
    if (f_open(&f, name, FA_READ) != FR_OK)
        return -1;
    long size = (long)f_size(&f);
    f_read(&f, to, most, &n);
    f_close(&f);
    return size;
}

/* ---- particles ---- */

double sim_random(void)
{
    rng ^= rng << 13;
    rng ^= rng >> 7;
    rng ^= rng << 17;
    return (double)(rng >> 11) * (1.0 / 9007199254740992.0) + 1e-17;
}
static double normal(void) { return sqrt(-2 * log(sim_random())) * cos(2 * PI * sim_random()); }

/* The value at x in a rising table */
static double at(const float *xs, const float *ys, int n, double x)
{
    int i = 1;
    while (i < n - 1 && (double)xs[i] < x)
        i++;
    return (double)ys[i - 1] + (x - (double)xs[i - 1]) / (double)(xs[i] - xs[i - 1]) * (double)(ys[i] - ys[i - 1]);
}

static void add_signal(int colour, int sensor, double t, double height)
{
    const instrument *ins = &trio_design;
    int kind = sensor <= SIDE45 ? 0 : sensor == VIOLET ? 1 : 2;
    int width = ins->usual[colour == BLUE ? 1 : 0]; /* the violet sheet is thinner */
    double top = floor(t);
    int phase = (int)((t - top) * PHASES);
    for (int k = 0; k < SPAN; k++)
        light[sensor][((uint64_t)top + (unsigned)k - SPAN / 2) % AHEAD] +=
            (float)height * ins->pulse[kind].shape[width][phase][k];
}

/* One test sphere. Sizes vary by 1 %. */
static void add_ball(double t)
{
    const spheres *b = &trio_spheres;
    int i = sim.ball - 1;
    double off = 0.01 * normal(), second = (double)b->second[i] * sim.gap[1], first = (double)b->first[i] * sim.gap[0];
    double cross[COLOURS] = {t - second - first, t - second, t};
    for (int c = 0; c < COLOURS; c++)
        for (int k = 0; k < SENSORS; k++)
            if (c == BLUE || k != VIOLET)
                add_signal(c, k, cross[c], sim.gain[c][k] * exp((double)b->log_height[i][c][k] + off * (double)b->slope[i][c]));
    sim.made++;
}

/* t: violet crossing, in samples */
static void add_particle(double t, double um)
{
    const instrument *ins = &trio_design;
    double flight = um * sqrt(sim.density);
    double second = sim.gap[1] * at(ins->um, ins->second, ins->sizes, flight), first = sim.gap[0] * at(ins->um, ins->first, ins->sizes, flight);
    double cross[COLOURS] = {t - second - first, t - second, t};
    int i = 1;
    while (i < ins->fit_sizes - 1 && (double)ins->fit_log_um[i] < log(um))
        i++;
    double part = (log(um) - (double)ins->fit_log_um[i - 1]) / (double)(ins->fit_log_um[i] - ins->fit_log_um[i - 1]);
    bool in_table = part >= 0 && um > 0.3;
    for (int s = 0; s < ins->signals && in_table; s++) {
        const int16_t *row = ins->fit + ((i - 1) * ins->materials + ins->materials / 2) * MAX_SIGNALS;
        double low = row[s], high = row[s + ins->materials * MAX_SIGNALS];
        double height = exp((low + part * (high - low) - 3000) / 1000);
        int c = ins->fit_signal[s][0], sensor = ins->fit_signal[s][1];
        if (sensor != VIOLET)
            add_signal(c, sensor, cross[c], sim.gain[c][sensor] * height);
    }
    add_signal(BLUE, VIOLET, t, sim.gain[BLUE][VIOLET] * exp(at(ins->small_um, ins->small_log, ins->steps, um)));
    sim.made++;
    sim.made_ug += PI / 6 * sim.density * um * um * um * 1e-6;
}

static void make_block(void)
{
    double end = (double)taken + BLOCK + 300;
    while (sim.per_s > 0 && next_particle < end) {
        double um = sim.um > 0 ? sim.um : 0.15 * exp(fabs(normal()) * 0.7);
        if (next_particle > (double)taken + 200 && sim.ball && sim_random() > sim.dust)
            add_ball(next_particle);
        else if (next_particle > (double)taken + 200)
            add_particle(next_particle, um > 3 ? 3 : um);
        next_particle += -log(sim_random()) * 3e6 / sim.per_s;
    }
    for (int i = 0; i < BLOCK; i++, taken++)
        for (int c = 0; c < SENSORS; c++) {
            float *l = &light[c][taken % AHEAD];
            double v = 300 + (double)*l + 2 * normal();
            *l = 0;
            v = v > trio_design.limit ? trio_design.limit : v;
            counter_past[c][taken % HISTORY] = (int16_t)lround(v);
        }
    counter_block(taken, sim.trig);
}

/* ---- the rest of the board ---- */

uint32_t board_ms(void) { return (uint32_t)(taken / 3000); }
void board_leds(bool measuring, bool fault) { (void)measuring, (void)fault; }

bool board_write(const char *text, int len)
{
    if (!sim.usb || log_n + (size_t)len + 1 > sizeof sim_log)
        return false;
    memcpy(sim_log + log_n, text, (size_t)len);
    log_n += (size_t)len;
    sim_log[log_n] = 0;
    return true;
}

void board_radio_power(bool on) { sim.radio = on; }
/* A line of 460 800 bit/s that keeps 16 KB */
static double line_free_at; /* s */
int board_radio_room(void)
{
    double waits = (line_free_at - (double)taken / 3e6) * 46080;
    return sim.radio ? 16384 - (int)(waits > 0 ? waits : 0) : 0;
}
void board_radio_write(const char *text, int n)
{
    if (n > board_radio_room()) {
        sim.radio_lost++;
        return;
    }
    line_free_at = fmax(line_free_at, (double)taken / 3e6) + n / 46080.0;
    size_t at = strlen(sim.radio_log);
    if (at + (size_t)n < sizeof sim.radio_log)
        memcpy(sim.radio_log + at, text, (size_t)n), sim.radio_log[at + (size_t)n] = 0;
}
const char *board_store_program(void) { return sim.stores++ ? "no" : NULL; }
void board_radio_load(void) { sim.radio_loads++; }
unsigned board_buttons(void) { return sim.buttons; }
void board_screen_light(bool on) { sim.screen_light = on; }
bool board_screen(const uint8_t *message, int n)
{
    static uint32_t since;
    if (sim.pictures && board_ms() - since < 50) /* 2 Mbit/s */
        return false;
    if (!message)
        return true;
    since = board_ms();
    memcpy(sim.screen, message, (size_t)n);
    sim.pictures++;
    return true;
}

bool board_send(const uint8_t *packet, int n)
{
    for (int i = 0; i < n; i++)
        switch (link_feed(&to_control, packet[i])) {
        case LINK_SENSORS:
            sim.sensors_n += link_struct(&to_control, &sim.sensors, sizeof sim.sensors);
            break;
        case LINK_CALIBRATION:
            sim.stored_n += link_struct(&to_control, &sim.stored, sizeof sim.stored);
            break;
        case LINK_COMMAND:
            snprintf(sim.command, sizeof sim.command, "%.250s", (const char *)to_control.data);
            break;
        default:
            break;
        }
    return true;
}

void sim_from_control(link_type_t type, const void *data, int n)
{
    static uint8_t packet[LINK_MAX + LINK_EXTRA];
    n = link_pack(packet, type, data, n);
    for (int i = 0; i < n; i++)
        from_control[from_in++ % sizeof from_control] = packet[i];
}

void board_receive(void)
{
    while (from_out != from_in)
        counter_link_byte(from_control[from_out++ % sizeof from_control]);
}

/* Time passes: samples, the control processor, and the work that can't wait */
static void pass(double seconds)
{
    uint64_t end = taken + (uint64_t)(seconds * 3e6);
    while (taken < end) {
        make_block();
        if (sim.air_on && board_ms() - last_air_ms >= 100) {
            last_air_ms = board_ms();
            if (sim.air.unix_s)
                sim.air.unix_s = 1800000000u + board_ms() / 1000;
            sim_from_control(LINK_AIR, &sim.air, sizeof sim.air);
        }
        if (sim.looks_per_block > 0 || rand() % -sim.looks_per_block == 0)
            card_wait();
    }
}



void sim_run(double seconds)
{
    uint64_t end = taken + (uint64_t)(seconds * 3e6);
    while (taken < end) {
        pass(64 / 3e6);
        if (sim.looks_per_block > 0 || rand() % -sim.looks_per_block == 0)
            counter_poll();
    }
}

void sim_start(uint64_t seed)
{
    memset(&sim, 0, sizeof sim);
    memset(light, 0, sizeof light);
    memset(counter_past, 0, sizeof counter_past);
    rng = 0x9E3779B97F4A7C15ull * (seed + 1);
    srand(1);
    taken = 0;
    next_particle = 60000;
    from_in = from_out = last_air_ms = 0;
    memset(&to_control, 0, sizeof to_control);
    sim.density = 1.5;
    sim.gap[0] = sim.gap[1] = 1;
    for (int k = 0; k < COLOURS * SENSORS; k++)
        sim.gain[k / SENSORS][k % SENSORS] = 1;
    sim.trig = sim.air_on = sim.usb = true;
    sim.card_blocks = 8u << 21;
    sim.looks_per_block = 1;
    sim.air = (link_air_t){.version = LINK_VERSION, .unix_s = 1800000000u, .measuring = 1, .speed = 1,
        .sample_cm3_s = 1, .temp_c = 25, .pressure_pa = 101325, .humidity = 40, .laser_ma = {66, 80, 90},
        .light = {1, 1, 1}, .violet_v = 160, .interval_s = 1, .raw = 10, .density = 1.65f, .inside_c = 33, .fan_rpm = 5400, .battery = 78, .minutes = 240};
    format();
    sim_clear();
    counter_init();
}

void sim_clear(void)
{
    log_n = 0;
    sim_log[0] = 0;
}

void sim_host(const char *line)
{
    while (*line)
        counter_host_byte(*line++);
    counter_host_byte('\n');
}

bool sim_saw(const char *text) { return strstr(sim_log, text) != NULL; }

double sim_value(const char *name)
{
    char key[64];
    const char *last = NULL, *p = sim_log;
    snprintf(key, sizeof key, "\"%s\":", name);
    while ((p = strstr(p, key)))
        last = p += strlen(key);
    return last && strncmp(last, "null", 4) ? atof(last) : (double)NAN;
}

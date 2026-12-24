#include "pages.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define TOP 26                 /* the title bar */
#define FOOT 214               /* the button bar */
#define NOTE 190               /* the line for warnings */

static picture_t *p;

static void text(const font_t *f, int x, int y, align_t a, const char *t) { draw_text(p, f, x, y, a, BLACK, t); }

/* A number with about three digits that matter, and commas in the thousands */
static const char *number(char out[24], float x, float unit_least)
{
    if (!isfinite(x))
        return "--";
    if (x > 9.9e6f)
        return "> 9,999,999";
    int places = x < 9.995f && unit_least < 0.1f ? 2 : x < 99.95f && unit_least < 1 ? 1 : 0;
    char s[24];
    snprintf(s, sizeof s, "%.*f", places, (double)x);
    int whole = (int)(strchr(s, '.') ? strchr(s, '.') - s : (long)strlen(s)), n = 0;
    for (int i = 0; s[i]; i++) {
        if (i && i < whole && (whole - i) % 3 == 0 && s[i - 1] != '-')
            out[n++] = ',';
        out[n++] = s[i];
    }
    out[n] = 0;
    return out;
}

/* ---- frame ---- */

button1_t button1(page_t page, const view_t *v)
{
    if (!v->heard)
        return B1_NOTHING;
    if (v->air.state & STATE_BUSY)
        return B1_STOP;
    if (page == PAGE_CALIBRATE)
        return B1_STEP;
    if (v->air.state & STATE_PERMIT)
        return B1_FORBID;
    return page == PAGE_WIRELESS ? B1_ALLOW : B1_START;
}

static void battery(int x, int y, const view_t *v)
{
    char t[16];
    float share = v->air.battery;
    draw_box(p, x, y, 30, 14, WHITE);
    draw_box(p, x + 2, y + 2, 26, 10, BLACK);
    draw_box(p, x + 30, y + 4, 3, 6, WHITE);
    if (!v->heard || !isfinite(share)) {
        draw_text(p, &font_small, x - 6, y - 1, RIGHT, WHITE, "?");
        return;
    }
    draw_box(p, x + 4, y + 4, (int)(22 * share / 100 + 0.5f), 6, WHITE);
    snprintf(t, sizeof t, "%s%.0f%%", v->air.state & STATE_CHARGING ? "+" : "", (double)share);
    draw_text(p, &font_small, x - 6, y - 1, RIGHT, WHITE, t);
}

static const char *state_text(const view_t *v)
{
    if (!v->heard)
        return "No answer";
    if (v->air.starts_in_s > 0)
        return "Starting";
    if (v->air.measuring)
        return "Measuring";
    if (v->air.state & STATE_BUSY)
        return "Working";
    return v->air.state & STATE_FAULT ? "Fault" : "Stopped";
}

static const char *const laser[3] = {"green", "red", "violet"};

static const char *step_title(const steps_t *t)
{
    static char title[24];
    if (t->task == TASK_AIM)
        snprintf(title, sizeof title, "Aim %s", laser[t->laser]);
    return t->task == TASK_AIM ? title : t->task == TASK_FLOW ? "Air flow" : t->task == TASK_SPHERES ? "Test spheres" : "Calibrate";
}

static void frame(page_t page, const view_t *v)
{
    static const char *const title[PAGES] = {"Particles", "Sizes", "Air", "Instrument", "Wireless", "Calibrate"};
    static const char *const label[] = {"Start", "Stop", "Allow start", "Forbid start", "", ""};
    const steps_t *t = page == PAGE_CALIBRATE ? v->steps : NULL;
    button1_t b1 = button1(page, v);
    draw_box(p, 0, 0, WIDE, TOP, BLACK);
    draw_text(p, &font_bold, 8, 5, LEFT, WHITE, t ? step_title(t) : title[page]);
    draw_text(p, &font_small, WIDE / 2, 5, CENTRE, WHITE, state_text(v));
    battery(360, 6, v);
    draw_box(p, 0, FOOT, WIDE, 2, BLACK);
    draw_box(p, WIDE / 3, FOOT, 1, TALL - FOOT, BLACK);
    draw_box(p, WIDE * 2 / 3, FOOT, 1, TALL - FOOT, BLACK);
    text(&font_bold, WIDE / 6, FOOT + 6, CENTRE, b1 == B1_STEP ? steps_label(t, 1) : label[b1]);
    text(&font_small, WIDE / 2, FOOT + 6, CENTRE, t ? steps_label(t, 2) : "Next page");
    text(&font_small, WIDE * 5 / 6, FOOT + 6, CENTRE, t ? steps_label(t, 3) : page != PAGE_WIRELESS ? "Light" : v->radio == RADIO_OFF ? "Switch on" : "Switch off");
}

/* A triangle with a mark in it */
static void sign(int x, int y, ink_t ink)
{
    for (int j = 0; j < 18; j++)
        draw_box(p, x + 10 - (j + 1) * 10 / 18, y + j, 2 * ((j + 1) * 10 / 18) + 1, 1, ink);
    ink = ink == BLACK ? WHITE : BLACK;
    draw_box(p, x + 9, y + 6, 3, 6, ink);
    draw_box(p, x + 9, y + 14, 3, 2, ink);
}

static const char *warning(const view_t *v)
{
    static const struct { uint32_t flag; const char *text; } t[] = {
        {AIR_BATTERY_LOW, "Battery low"},
        {AIR_SPEED_FAR, "Air speed far off, counts doubtful"},
        {AIR_NO_PRESSURE, "Nozzle pressure sensor does not answer"},
        {AIR_NO_FLOW, "Sample flow unknown"},
        {AIR_VIOLET_OFF, "Violet sensor supply not right"},
        {AIR_LIGHT_ODD, "Laser light far from its stored value"},
        {AIR_SPEED_OFF, "Air speed off target"},
        {AIR_PUMP_HIGH, "Pump near full speed: change the filter"},
        {AIR_NO_OUTSIDE, "Outside air sensor not plugged in"},
        {AIR_NO_WEATHER, "Air pressure sensor does not answer"},
        {AIR_NO_PUMP_TEMP, "Pump temperature unknown"},
        {AIR_CLOCK_UNSET, "Clock not set"},
        {AIR_LIGHT_UNKNOWN, "No stored value for the laser light"},
        {AIR_NOT_CALIBRATED, "Not calibrated"},
    };
    if (!v->heard)
        return "The laser processor does not answer";
    /* Before the first start, nothing is known about the air */
    uint32_t idle = AIR_SPEED_FAR | AIR_SPEED_OFF | AIR_VIOLET_OFF | AIR_LIGHT_ODD | AIR_LIGHT_UNKNOWN | AIR_PUMP_HIGH;
    uint32_t flags = v->air.flags & ~(v->air.measuring ? 0 : idle);
    if (v->card == CARD_FAULT)
        return "Memory card fault: nothing is saved";
    if (v->card == CARD_FULL)
        return "Memory card full: nothing is saved";
    if (flags & AIR_BATTERY_LOW)
        return t[0].text;
    if (v->card == CARD_NONE)
        return "No memory card: nothing is saved";
    for (unsigned i = 0; i < sizeof t / sizeof *t; i++)
        if (flags & t[i].flag)
            return t[i].text;
    return NULL;
}

static void note(const view_t *v)
{
    const char *w = warning(v);
    if (!w)
        return;
    sign(8, NOTE + 1, BLACK);
    text(&font_small, 36, NOTE + 2, LEFT, w);
}

/* Words in as many lines as they need, at most `lines` */
static void paragraph(const font_t *f, int x, int y, int wide, int lines, ink_t ink, const char *t)
{
    while (*t && lines--) {
        char line[80];
        int n = 0, good = 0;
        while (t[n] && n < (int)sizeof line - 1) {
            line[n] = t[n];
            line[n + 1] = 0;
            if (text_width(f, line) > wide)
                break;
            n++;
            if (!t[n] || t[n] == ' ')
                good = n;
        }
        n = good ? good : n ? n : 1;
        line[n] = 0;
        draw_text(p, f, x, y, LEFT, ink, line);
        y += f->tall + 4;
        t += n;
        while (*t == ' ')
            t++;
    }
}

/* Over the page: what must not be missed */
static void alarm(const view_t *v)
{
    char t[40];
    const char *head, *words;
    if (v->heard && v->air.starts_in_s > 0) {
        snprintf(t, sizeof t, "Lasers on in %.0f s", (double)ceilf(v->air.starts_in_s));
        head = t;
        words = "Keep the cover closed. Button 1 stops the start.";
    } else if (v->heard && v->air.state & STATE_FAULT) {
        head = "Stopped by a fault";
        words = v->message;
    } else if (v->refused) {
        head = "Not possible";
        words = v->message;
    } else {
        return;
    }
    draw_box(p, 0, TOP, WIDE, NOTE - TOP, WHITE);
    draw_box(p, 14, TOP + 36, WIDE - 28, 104, BLACK);
    sign(26, TOP + 48, WHITE);
    draw_text(p, &font_middle, 58, TOP + 44, LEFT, WHITE, head);
    paragraph(&font_bold, 26, TOP + 78, WIDE - 52, 3, WHITE, words);
}

/* ---- pages ---- */

static void count_page(const view_t *v)
{
    char n[24];
    const char *big = number(n, v->result ? v->per_cm3 : NAN, 0.01f);
    bool fits = text_width(&font_big, big) < 236;
    text(fits ? &font_big : &font_middle, 12, fits ? 62 : 82, LEFT, strcmp(big, "--") ? big : "-");
    text(&font_small, 12, 128, LEFT, "particles per cm" CUBED);
    text(&font_small, 12, 150, LEFT, "0.1 to 10 " MICRO "m");
    draw_box(p, 252, 40, 1, 140, BLACK);
    const struct { const char *name; float ug; } pm[] = {{"PM1", v->pm1}, {"PM2.5", v->pm2_5}, {"PM10", v->pm10}};
    for (int i = 0; i < 3; i++) {
        text(&font_small, 264, 48 + 40 * i, LEFT, pm[i].name);
        text(&font_middle, 390, 42 + 40 * i, RIGHT, number(n, v->result ? pm[i].ug : NAN, 0.1f));
    }
    text(&font_small, 390, 164, RIGHT, MICRO "g/m" CUBED);
}

#define PLOT_X 52
#define PLOT_W 336
#define PLOT_Y 40
#define PLOT_H 126

static void sizes_page(const view_t *v, void (*pause)(void))
{
    float most = 0;
    for (int i = 0; i < CLASSES && v->result; i++)
        most = isfinite(v->bins[i]) && v->bins[i] > most ? v->bins[i] : most;
    int up = most > 0 ? (int)ceilf(log10f(most)) : 3;
    up = up < 0 ? 0 : up;
    char t[16];
    for (int k = 0; k <= 4; k++) { /* four decades */
        int y = PLOT_Y + PLOT_H * k / 4, e = up - k;
        for (int x = PLOT_X; x < PLOT_X + PLOT_W; x += k == 4 ? 1 : 4)
            draw_box(p, x, y, 1, 1, BLACK);
        snprintf(t, sizeof t, "%.*f%s", e < 0 ? -e : 0, pow(10, e >= 4 ? e - 3 : e), e >= 4 ? "k" : "");
        text(&font_small, PLOT_X - 5, y - 8, RIGHT, t);
        pause();
    }
    draw_box(p, PLOT_X, PLOT_Y, 1, PLOT_H, BLACK);
    static const struct { float um; const char *name; } mark[] = {{0.1f, "0.1"}, {0.3f, "0.3"}, {1, "1"}, {3, "3"}, {10, "10 " MICRO "m"}};
    for (int i = 0; i < 5; i++) {
        int x = PLOT_X + (int)((float)PLOT_W * log10f(mark[i].um / 0.1f) / 2);
        draw_box(p, x, PLOT_Y + PLOT_H, 1, 5, BLACK);
        text(&font_small, i == 4 ? WIDE - 2 : x, PLOT_Y + PLOT_H + 6, i == 4 ? RIGHT : CENTRE, mark[i].name);
    }
    for (int i = 0; i < CLASSES && v->result; i++) {
        if (!(v->bins[i] > 0))
            continue;
        int tall = (int)((float)PLOT_H * (log10f(v->bins[i]) - (float)(up - 4)) / 4);
        int x = PLOT_X + PLOT_W * i / CLASSES;
        if (tall > 0)
            draw_box(p, x + 2, PLOT_Y + PLOT_H - tall, PLOT_W / CLASSES - 2, tall, BLACK);
    }
    draw_box(p, 250, PLOT_Y - 10, 148, 18, WHITE);
    text(&font_small, 390, PLOT_Y - 10, RIGHT, "per cm" CUBED " and class");
}

static int row_y;
static void row(const char *name, const char *value)
{
    text(&font_small, 12, row_y, LEFT, name);
    text(&font_bold, 390, row_y, RIGHT, value);
    row_y += 25;
}

static const char *with(char t[40], const char *format, float x)
{
    if (!isfinite(x))
        return "unknown";
    snprintf(t, 40, format, (double)x);
    return t;
}

static void air_page(const view_t *v)
{
    char t[40];
    const link_air_t *a = &v->air;
    bool outside = !(a->flags & AIR_NO_OUTSIDE);
    row("Outside temperature", outside ? with(t, "%.1f " DEGREES "C", a->temp_c) : "no sensor");
    row("Outside humidity", outside ? with(t, "%.0f %%", a->humidity) : "no sensor");
    row("Air pressure", with(t, "%.0f hPa", a->flags & AIR_NO_WEATHER ? NAN : a->pressure_pa / 100));
    row("Sample flow", with(t, "%.2f cm" CUBED "/s", a->flags & AIR_NO_FLOW ? NAN : a->sample_cm3_s));
    row("Air speed at the lasers", with(t, "%.0f %% of target", 100 * a->speed));
    row("Inside temperature", with(t, "%.0f " DEGREES "C", a->inside_c));
}

static void self_page(const view_t *v)
{
    char t[40], u[40];
    const link_air_t *a = &v->air;
    if (!isfinite(a->battery))
        row("Battery", "unknown");
    else if (a->state & STATE_EXTERNAL || !isfinite(a->minutes))
        row("Battery", (snprintf(t, sizeof t, "%.0f %%, %s", (double)a->battery,
                                 a->state & STATE_CHARGING ? "charging" : "plugged in"), t));
    else
        row("Battery", (snprintf(t, sizeof t, "%.0f %%, %d h %02d min left", (double)a->battery,
                                 (int)a->minutes / 60, (int)a->minutes % 60), t));
    if (v->card != CARD_READY)
        row("Memory card", card_state_text(v->card));
    else
        row("Memory card", with(t, "%.1f GB free", v->card_free_gb));
    snprintf(u, sizeof u, "OPC%05d.TXT", v->card_file);
    row("File", v->card == CARD_READY ? u : "none");
    snprintf(u, sizeof u, "%04d-%02d-%02d %02d:%02d UTC", v->clock.year, v->clock.month, v->clock.day, v->clock.hour,
             v->clock.minute);
    row("Clock", v->clock_set ? u : "not set");
    snprintf(u, sizeof u, "%.0f / %.0f / %.0f mA", (double)a->laser_ma[0], (double)a->laser_ma[1], (double)a->laser_ma[2]);
    row("Lasers", v->heard ? u : "unknown");
    row("Fan", with(t, "%.0f turns/min", a->fan_rpm));
}

static void wireless_page(const view_t *v)
{
    static const char *const state[] = {"off", "starting", "on", "connected"};
    row("Wireless", state[v->radio]);
    row("Network", v->radio == RADIO_OFF ? "none" : v->radio_name);
    row("Remote start", v->air.state & STATE_PERMIT ? "allowed" : "not allowed");
    paragraph(&font_small, 12, row_y + 4, WIDE - 24, 3, BLACK,
              v->radio == RADIO_OFF ? "Switch it on over USB, with a password of your own: wireless on PASSWORD"
                                    : "Button 1 allows a start from afar. The lamps blink for 10 s before the lasers come on.");
}

/* ---- guided calibration ---- */

static void tick(int x, int y)
{
    for (int i = 0; i < 5; i++)
        draw_box(p, x + i, y + 6 + i, 3, 3, BLACK);
    for (int i = 0; i < 10; i++)
        draw_box(p, x + 4 + i, y + 10 - i, 3, 3, BLACK);
}

static void list_page(const steps_t *t)
{
    static const char *const name[STEP_ROWS] = {"Aim the green laser", "Aim the red laser", "Aim the violet laser", "Test the air flow",
                                                "Check with test spheres"};
    char n[4];
    for (int i = 0; i < STEP_ROWS; i++) {
        int y = 36 + 30 * i;
        bool here = i == t->cursor;
        if (here)
            draw_box(p, 6, y - 5, WIDE - 12, 28, BLACK);
        snprintf(n, sizeof n, "%d", i + 1);
        draw_text(p, &font_bold, 16, y, LEFT, here ? WHITE : BLACK, n);
        draw_text(p, here ? &font_bold : &font_small, 40, y, LEFT, here ? WHITE : BLACK, name[i]);
        if (steps_done(t, i)) {
            draw_box(p, 366, y - 1, 20, 20, WHITE);
            tick(368, y + 1);
        }
    }
}

/* A bar from 0 to 100 %, the good part marked below it */
static void bar(int y, float share, float low, float high)
{
    int x = 20, wide = WIDE - 40;
    float s = share < 0 ? 0 : share > 1 ? 1 : share;
    draw_box(p, x, y, wide, 22, BLACK);
    draw_box(p, x + 2, y + 2, wide - 4, 18, WHITE);
    draw_box(p, x + 2, y + 2, (int)((float)(wide - 4) * s), 18, BLACK);
    if (!(high > 0))
        return;
    int a = x + (int)((float)wide * low), b = x + (int)((float)wide * high);
    draw_box(p, a, y - 5, 2, 32, INVERT);
    draw_box(p, b, y - 5, 2, 32, INVERT);
    draw_box(p, a, y + 28, b - a + 2, 5, BLACK);
    text(&font_small, (a + b) / 2, y + 34, CENTRE, "good");
}

/* What to turn after a reading with a pin */
static void aim_words(const link_guide_t *g, const char **head, char words[100])
{
    static const char *const height[TURNS] = {"Both screws 1 hour", "Both screws half an hour", "Both screws one nudge",
                                              "Front screw alone, one nudge"};
    float s = g->share, near = s < 0.5f ? s : 1 - s;
    if (g->passed) {
        *head = "Done";
        snprintf(words, 100, "%s", g->pin == PIN_CENTRE && g->was_far ? "Then check the height pin once more: Next step." : "Next step.");
    } else if (g->pin == PIN_HEIGHT) {
        *head = s < 0.5f ? "Sheet too high" : "Sheet too low";
        snprintf(words, 100, "%s %s", height[g->turn < TURNS ? g->turn : TURN_FRONT], s < 0.5f ? "anticlockwise" : "clockwise");
    } else {
        bool front = s > 0.5f;
        const char *much = near < 0.05f ? "1 hour" : near < 0.10f ? "4 nudges" : near < 0.15f ? "3 nudges" : near < 0.25f ? "2 nudges" : "1 nudge";
        *head = front ? "Sheet too far to the front" : "Sheet too far to the back";
        snprintf(words, 100, "Front screw %s %s, back screw %s %s", much, front ? "anticlockwise" : "clockwise", much,
                 front ? "clockwise" : "anticlockwise");
    }
}

static void aim_page(const steps_t *t)
{
    static const char *const todo[PINS] = {"Blank pin (no groove)", "Fit the pin with %d groove%s", "Fit the centre pin"};
    char line[80], n[40];
    snprintf(n, sizeof n, todo[t->pin], t->laser + 1, t->laser ? "s" : "");
    snprintf(line, sizeof line, "Step %d of 3: %s", t->pin + 1, n);
    text(&font_bold, 12, 34, LEFT, line);
    text(&font_small, 12, 56, LEFT, "Key out before each lift. Closed: button 1.");
    if (t->guide.state == GUIDE_WORKING) {
        text(&font_middle, WIDE / 2, 112, CENTRE, "Measuring");
        return;
    }
    if (!steps_reading(t)) {
        if (t->pin == PIN_BLANK)
            paragraph(&font_small, 12, 92, WIDE - 24, 5, BLACK, "Work on battery, with the supply plug out, and with autostart and wireless off. "
                      "Before each lift: pull the key and see the green lamp go dark.");
        return;
    }
    if (t->pin == PIN_BLANK) {
        text(&font_middle, WIDE / 2, 100, CENTRE, "Full light stored");
        text(&font_small, WIDE / 2, 136, CENTRE, "Press Next step.");
        return;
    }
    const char *head;
    char words[100];
    aim_words(&t->guide, &head, words);
    bar(86, t->guide.share, AIM_EDGE(t->pin), 1 - AIM_EDGE(t->pin));
    text(&font_bold, 12, 142, LEFT, head);
    snprintf(line, sizeof line, "%.0f %%", (double)(100 * t->guide.share));
    text(&font_bold, 388, 142, RIGHT, line);
    paragraph(&font_bold, 12, 164, WIDE - 24, 2, BLACK, words);
}

static void flow_page(const steps_t *t)
{
    char line[60];
    const link_guide_t *g = &t->guide;
    text(&font_small, 12, 34, LEFT, "Cover closed, inlet free. Press button 1.");
    if (g->state == GUIDE_WORKING) {
        text(&font_middle, WIDE / 2, 100, CENTRE, "Measuring");
        return;
    }
    if (!steps_reading(t))
        return;
    snprintf(line, sizeof line, "%.0f cm" CUBED "/min", (double)g->flow);
    text(&font_middle, 12, 62, LEFT, line);
    snprintf(line, sizeof line, "wanted %.0f", (double)FLOW_CM3_MIN);
    text(&font_small, 388, 72, RIGHT, line);
    bool low = g->flow < (1 - FLOW_SHARE) * FLOW_CM3_MIN, high = g->flow > (1 + FLOW_SHARE) * FLOW_CM3_MIN;
    text(&font_bold, 12, 104, LEFT, g->passed ? "Passed" : low ? "Too little air" : high ? "Too much air" : "Air speed not steady");
    paragraph(&font_small, 12, 128, WIDE - 24, 3, BLACK,
              g->passed ? "Go on with the test spheres."
              : low     ? "Look for a blocked inlet, a bent hose, or a hose that is off at the flow sensor."
              : high    ? "Look for a blocked clean-air filter, or a bent or loose hose behind it."
                        : "Look at the nozzle's pressure hoses.");
}

static void spheres_page(const steps_t *t)
{
    char line[60];
    const spheres_result_t *r = &t->result;
    float um = trio_spheres.um[t->size];
    if (t->run == RUN_PICK || t->run == RUN_WAIT) {
        text(&font_small, 12, 36, LEFT, "Size on the bottle");
        snprintf(line, sizeof line, "%.1f " MICRO "m", (double)um);
        text(&font_middle, 390, 30, RIGHT, line);
        paragraph(&font_small, 12, 72, WIDE - 24, 5, BLACK,
                  "Pick the size with button 2. Lead the spheres to the inlet with the nebulizer, wait one minute, then press button 1.");
        return;
    }
    if (t->run == RUN_ON) {
        text(&font_middle, WIDE / 2, 60, CENTRE, "Measuring spheres");
        bar(110, t->progress, 0, 0);
        text(&font_small, WIDE / 2, 144, CENTRE, "Stops by itself after 3 minutes at most");
        return;
    }
    if (t->stored) {
        text(&font_middle, 12, 50, LEFT, "Stored");
        paragraph(&font_bold, 12, 88, WIDE - 24, 3, BLACK, "Now run once more to check it, best with spheres of another size.");
        return;
    }
    if (r->wrong || r->like_um > 0) {
        text(&font_middle, 12, 40, LEFT, "No result");
        snprintf(line, sizeof line, "These look like %.1f " MICRO "m spheres.", (double)r->like_um);
        paragraph(&font_bold, 12, 78, WIDE - 24, 4, BLACK, r->wrong ? r->wrong : line);
        return;
    }
    static const char *const name[3] = {"Green finds", "Red finds", "Violet finds"};
    for (int c = 0; c < 3; c++) {
        snprintf(line, sizeof line, "%.2f " MICRO "m", (double)r->um[c]);
        row(name[c], line);
    }
    float a = 100 * (r->late[0] - 1), b = 100 * (r->late[1] - 1);
    snprintf(line, sizeof line, "%+.1f %% and %+.1f %%", (double)a, (double)b);
    row("Flight times off by", line);
    snprintf(line, sizeof line, "%s for %.1f " MICRO "m", r->passed ? "Passed" : "Not right yet", (double)um);
    text(&font_bold, 12, row_y + 4, LEFT, line);
    text(&font_small, 12, row_y + 26, LEFT,
         r->passed ? t->guide.done & DONE_SPHERES ? "The calibration is right." : "Press Store to keep it."
         : r->storable ? "Press Store to correct it." : "Too far off to correct: check the size and the aim.");
}

static void calibrate_page(const steps_t *t)
{
    switch (t->task) {
    case TASK_AIM: aim_page(t); break;
    case TASK_FLOW: flow_page(t); break;
    case TASK_SPHERES: spheres_page(t); break;
    default: list_page(t); break;
    }
}

void page_draw(picture_t *to, page_t page, const view_t *v, void (*pause)(void))
{
    p = to;
    draw_clear(p);
    pause();
    row_y = 36;
    frame(page, v);
    pause();
    switch (page) {
    case PAGE_COUNT: count_page(v); break;
    case PAGE_SIZES: sizes_page(v, pause); break;
    case PAGE_AIR: air_page(v); break;
    case PAGE_SELF: self_page(v); break;
    case PAGE_WIRELESS: wireless_page(v); break;
    default: calibrate_page(v->steps); break;
    }
    pause();
    alarm(v);
    /* While aiming, some parts are not fitted yet: their warnings would only be in the way */
    if (page != PAGE_CALIBRATE || !v->heard)
        note(v);
}

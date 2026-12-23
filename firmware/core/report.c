#include "report.h"
#include "board_api.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static void add(report_t *r, const char *fmt, ...)
{
    va_list ap;
    int room = (int)sizeof r->text - r->len - 4; /* keep room for the ending */
    if (r->full)
        return;
    va_start(ap, fmt);
    int n = vsnprintf(r->text + r->len, (size_t)room, fmt, ap);
    va_end(ap);
    if (n < 0 || n >= room)
        r->full = true; /* drop this item, keep the rest */
    else
        r->len += n;
}

void report_begin(report_t *r, const char *type)
{
    r->len = 0;
    r->full = false;
    add(r, "{\"type\":\"%s\"", type);
}

static void number(report_t *r, double v, int decimals)
{
    if (isfinite(v))
        add(r, "%.*f", decimals, v);
    else
        add(r, "null");
}

void report_num(report_t *r, const char *name, double v, int decimals)
{
    add(r, ",\"%s\":", name);
    number(r, v, decimals);
}

void report_text(report_t *r, const char *name, const char *v)
{
    add(r, ",\"%s\":\"%s\"", name, v);
}

void report_bool(report_t *r, const char *name, bool v)
{
    add(r, ",\"%s\":%s", name, v ? "true" : "false");
}

void report_list(report_t *r, const char *name, const float *v, int n, int decimals)
{
    add(r, ",\"%s\":[", name);
    for (int i = 0; i < n; i++) {
        if (i)
            add(r, ",");
        number(r, v[i], decimals);
    }
    add(r, "]");
}

void report_words(report_t *r, const char *name) { add(r, ",\"%s\":[", name); }

void report_word(report_t *r, const char *w)
{
    add(r, r->text[r->len - 1] == '[' ? "\"%s\"" : ",\"%s\"", w);
}

void report_words_end(report_t *r) { add(r, "]"); }

bool report_send(report_t *r)
{
    if (r->full) {
        /* Never send broken JSON. No report is this long; a test checks it. */
        static const char msg[] = "{\"type\":\"error\",\"message\":\"report too long\"}\n";
        return board_write(msg, sizeof msg - 1);
    }
    memcpy(r->text + r->len, "}\n", 3);
    return board_write(r->text, r->len + 2);
}

int base64(char *out, const uint8_t *in, int n)
{
    static const char abc[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char *p = out;
    for (int i = 0; i < n; i += 3) {
        uint32_t v = (uint32_t)in[i] << 16 | (i + 1 < n ? (uint32_t)in[i + 1] << 8 : 0) |
                     (i + 2 < n ? in[i + 2] : 0);
        *p++ = abc[v >> 18];
        *p++ = abc[v >> 12 & 63];
        *p++ = i + 1 < n ? abc[v >> 6 & 63] : '=';
        *p++ = i + 2 < n ? abc[v & 63] : '=';
    }
    return (int)(p - out);
}

#include "radio.h"
#include "counter_board.h"
#include "download.h"
#include <stdio.h>
#include <string.h>

static struct {
    radio_t state;
    char password[PASSWORD_MOST + 1]; /* forgotten without power */
    char line[64];
    uint32_t n;
} r;

void radio_init(void) { memset(&r, 0, sizeof r); }
radio_t radio_state(void) { return r.state; }

bool radio_allows(const char *t)
{
    static const char *const may[] = {"start", "stop", "status", "get"};
    for (unsigned i = 0; i < sizeof may / sizeof *may; i++)
        if (!strcmp(t, may[i]))
            return true;
    return !strncmp(t, "time ", 5) && strlen(t) == 15 && strspn(t + 5, "0123456789") == 10;
}

static void say(const char *text) { board_radio_write(text, (int)strlen(text)); }

static void on(void)
{
    board_radio_power(true);
    r.state = RADIO_STARTING;
    r.n = 0;
}

/* The radio has started, perhaps again. It keeps no password itself. */
static void hello(void)
{
    char t[PASSWORD_MOST + 16];
    download_stop();
    r.state = RADIO_STARTING;
    snprintf(t, sizeof t, "password %s\n", r.password);
    say(t);
}

static void off(void)
{
    download_stop();
    board_radio_power(false);
    r.state = RADIO_OFF;
}

const char *radio_command(const char *t)
{
    if (!strcmp(t, "wireless off")) {
        off();
        return NULL;
    }
    if (strncmp(t, "wireless on ", 12))
        return "use: wireless on PASSWORD, or: wireless off";
    t += 12;
    size_t n = strlen(t);
    if (n < PASSWORD_LEAST || n > PASSWORD_MOST)
        return "the password needs 12 to 63 letters";
    for (size_t i = 0; i < n; i++)
        if (t[i] <= ' ' || t[i] > '~')
            return "the password may hold plain letters, digits and signs, but no spaces";
    memcpy(r.password, t, n + 1);
    off(); /* the old password must not go on working */
    on();
    return NULL;
}

const char *radio_switch(void)
{
    if (r.state != RADIO_OFF) {
        off();
        return NULL;
    }
    if (!*r.password)
        return "set a password over USB first: wireless on PASSWORD";
    on();
    return NULL;
}

const char *radio_byte(char c)
{
    if (r.state == RADIO_OFF)
        return NULL;
    if (c != '\n') {
        if (r.n < sizeof r.line)
            r.line[r.n] = c;
        r.n += r.n <= sizeof r.line;
        return NULL;
    }
    uint32_t n = r.n;
    r.n = 0;
    if (n >= sizeof r.line || memchr(r.line, 0, n))
        return NULL;
    r.line[n] = 0;
    /* words of its own, about its state */
    if (!strcmp(r.line, "hello"))
        hello();
    else if (!strcmp(r.line, "ready") || !strcmp(r.line, "left")) {
        r.state = RADIO_WAITING;
        download_stop();
    } else if (!strcmp(r.line, "joined"))
        r.state = RADIO_CONNECTED;
    else if (r.state == RADIO_CONNECTED && download_ask(r.line))
        ;
    else if (radio_allows(r.line))
        return r.line;
    else
        say("{\"type\":\"error\",\"message\":\"not allowed over wireless\"}\n");
    return NULL;
}

void radio_write(const char *text, int len)
{
    if (r.state == RADIO_CONNECTED)
        board_radio_write(text, len);
}

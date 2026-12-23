/* A simulated counter behind a serial port, to try the commands and
 * tools/openopc.py without a board. Linux and macOS.
 *
 *   build/host/simulate [particles per cm3 [CARD]]
 *
 * prints the name of the port, for openopc.py --port NAME. Runs in real time.
 * With CARD, a simulated memory card is saved under that name every 10 s, as an
 * image that mtools or a loop mount can read.
 */
#define _GNU_SOURCE
#include "sim_board.h"
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

int checks_failed;

static double seconds(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + 1e-9 * (double)t.tv_nsec;
}

int main(int argc, char **argv)
{
    int port = posix_openpt(O_RDWR | O_NOCTTY);
    if (port < 0 || grantpt(port) || unlockpt(port)) {
        perror("pty");
        return 1;
    }
    int keep = open(ptsname(port), O_RDWR | O_NOCTTY); /* stays open between users */
    struct termios raw;
    tcgetattr(keep, &raw);
    cfmakeraw(&raw);
    tcsetattr(keep, TCSANOW, &raw);
    fcntl(port, F_SETFL, O_NONBLOCK);
    printf("%s\n", ptsname(port));
    fflush(stdout);

    memset(sim.flash, 0xFF, sizeof sim.flash);
    memset(sim.cover_log, 0xFF, sizeof sim.cover_log);
    if (argc > 2) {
        sim_card = (sim_card_t){.there = true, .busy_ms = 2};
        sim_card_format(false, 0);
    }
    sim_reset(1);
    sim_lift_cover();
    sim_clear();
    sim.signal.per_cm3 = argc > 1 ? atof(argv[1]) : 100;
    char line[128];
    size_t len = 0;
    double start = seconds();
    for (;;) {
        char c;
        while (read(port, &c, 1) == 1) {
            if (c == '\n') {
                line[len] = 0;
                len = 0;
                sim_command(line);
            } else if (len < sizeof line - 1) {
                line[len++] = c;
            }
        }
        sim_run(1);
        if (argc > 2 && sim.ms % 10000 == 0)
            sim_card_save(argv[2]);
        size_t n = strlen(sim_log), sent = 0;
        for (int tries = 0; sent < n && tries < 200;) {
            ssize_t k = write(port, sim_log + sent, n - sent);
            if (k > 0) {
                sent += (size_t)k;
                tries = 0;
            } else { /* full: wait a little, then drop it if nobody reads */
                tries++;
                usleep(1000);
            }
        }
        sim_clear();
        if (sim.ms / 1000.0 > seconds() - start)
            usleep(1000);
    }
}

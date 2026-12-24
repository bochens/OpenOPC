/* Runs the counting code on an emulated Cortex-M55 (qemu's mps3-an547 board) for test_speed.py. Not part of the firmware.
 *
 * argv: file of samples, file for the particles found, clock cycles for one timer step in the search and in the measuring,
 * clock cycles between two samples. The timer counts instructions, 31.25 for each step. */
#include "scatter.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { AT_ONCE = 64, MOST = 12000 };
extern uint32_t stack_top, data_from, data_at, data_end, bss_at, bss_end;
int main(void); void initialise_monitor_handles(void); void start(void); void go(void); void _init(void); void _fini(void);
void _init(void) {}
void _fini(void) {}
static void crashed(void) { exit(99); }
__attribute__((section(".vectors"), used)) const void *const vectors[8] = { &stack_top, start, crashed, crashed, crashed, crashed, crashed, crashed };
__attribute__((naked)) void start(void) { __asm volatile("ldr r0, =0xE000ED88\n ldr r1, [r0]\n orr r1, r1, #0xF00000\n str r1, [r0]\n dsb\n isb\n b go"); }   /* switch the float unit on */
__attribute__((used, noinline)) void go(void)
{
    memcpy(&data_at, &data_from, (size_t)((char *)&data_end - (char *)&data_at)); memset(&bss_at, 0, (size_t)((char *)&bss_end - (char *)&bss_at));
    initialise_monitor_handles(); exit(main());
}

static volatile uint32_t *const timer = (volatile uint32_t *)0xE000E010;                 /* counts down */
static finder f; static int16_t ring[SENSORS][HISTORY]; static particle found[MOST]; static uint32_t many;
static void keep(const particle *p, void *user) { (void)user; if (many < MOST) found[many++] = *p; }
static float steps(uint32_t since) { return (float)((since - timer[2]) & 0xffffff); }

int main(void)
{
    static int16_t in[AT_ONCE][SENSORS]; static char from[200], to[200]; float price[2], each;
    if (scanf("%199s %199s %f %f %f", from, to, &price[0], &price[1], &each) != 5) return 1;
    FILE *file = fopen(from, "rb"); if (!file) return 2;
    timer[1] = 0xffffff; timer[2] = 0; timer[0] = 5; finder_start(&f, &trio_design, (const int16_t (*)[HISTORY])ring, keep, NULL);
    uint32_t n = 0, looks = 0; double ready = 0, first = 0, second = 0;                    /* in samples; `ready`: when finder_look is free again */
    while (fread(in, sizeof in, 1, file) == 1) {
        for (int i = 0; i < AT_ONCE; i++) for (int s = 0; s < SENSORS; s++) ring[s][(n + (unsigned)i) % HISTORY] = in[i][s];
        n += AT_ONCE; uint32_t t = timer[2]; finder_search(&f, n); float q = steps(t) * price[0]; first += (double)q;
        const float left = 1 - q / AT_ONCE / each;
        while (ready <= n) {                                                              /* what the search leaves goes to whatever waits */
            t = timer[2]; if (!finder_look(&f)) break;
            q = steps(t) * price[1]; second += (double)q; looks++;
            if (ready < n - (double)AT_ONCE) ready = n - (double)AT_ONCE;
            ready += (double)(q / each / left);
        }
    }
    finder_finish(&f); while (finder_look(&f)) looks++;
    fclose(file); file = fopen(to, "wb"); if (!file) return 3;
    fwrite(found, sizeof *found, many, file); fclose(file);
    printf("%lu %lu %lu %.0f %.0f %lu\n", (unsigned long)n, (unsigned long)looks, (unsigned long)many, first, second, (unsigned long)(f.missed + f.late));
    return 0;
}

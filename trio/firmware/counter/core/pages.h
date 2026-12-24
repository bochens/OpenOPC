/* What the screen shows. Faults are words and shapes, because it has no colours. */
#ifndef TRIO_PAGES_H
#define TRIO_PAGES_H
#include "card.h"
#include "clock.h"
#include "draw.h"
#include "link.h"
#include "results.h"
#include "steps.h"

typedef enum { PAGE_COUNT, PAGE_SIZES, PAGE_AIR, PAGE_SELF, PAGE_WIRELESS, PAGE_CALIBRATE, PAGES } page_t;
typedef enum { RADIO_OFF, RADIO_STARTING, RADIO_WAITING, RADIO_CONNECTED } radio_t;

typedef struct {
    bool heard;                /* the control processor answers. If not, air is old */
    link_air_t air;
    bool result;               /* the numbers below are from this measurement */
    float per_cm3, pm1, pm2_5, pm10, bins[CLASSES]; /* NAN if unknown */
    card_state_t card;
    int card_file;
    float card_free_gb;        /* NAN if unknown */
    bool clock_set;
    date_t clock;
    const char *message;       /* the last fault or refusal, in words */
    bool refused;              /* show it, though it is no fault */
    radio_t radio;
    const char *radio_name;
    steps_t *steps;            /* the guided calibration */
} view_t;

/* What button 1 does now */
typedef enum { B1_START, B1_STOP, B1_ALLOW, B1_FORBID, B1_STEP, B1_NOTHING } button1_t;
button1_t button1(page_t page, const view_t *v);

/* pause is called every now and then, for work that can't wait */
void page_draw(picture_t *p, page_t page, const view_t *v, void (*pause)(void));
#endif

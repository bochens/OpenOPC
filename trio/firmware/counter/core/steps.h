/* The guided calibration: which step the screen shows, and what the three
 * buttons do there. The work itself is done by the control processor (aiming
 * and air flow) and by spheres.c. */
#ifndef TRIO_STEPS_H
#define TRIO_STEPS_H
#include "link.h"
#include "spheres.h"

typedef enum { TASK_LIST, TASK_AIM, TASK_FLOW, TASK_SPHERES } task_t;
enum { STEP_ROWS = 5 };        /* aim green, red, violet, air flow, spheres */
typedef enum { RUN_PICK, RUN_WAIT, RUN_ON, RUN_RESULT } run_t;

typedef struct {
    task_t task;
    int cursor;                /* row of the list */
    int laser, pin;
    int size;                  /* row of trio_spheres */
    run_t run;
    float progress;            /* 0 to 1 */
    bool stored;               /* the result was stored */
    spheres_result_t result;
    link_guide_t guide;        /* what the control processor says */
    bool heard;
} steps_t;

void steps_init(steps_t *t);
/* True if an aiming was interrupted by a power cut: show it again */
bool steps_heard(steps_t *t, const link_guide_t *g);
bool steps_done(const steps_t *t, int row);
bool steps_working(const steps_t *t);
/* The last reading belongs to the step on the screen */
bool steps_reading(const steps_t *t);
/* What to send once the control processor saw button 1 too */
const char *steps_command(const steps_t *t);
typedef enum { STEP_NOTHING, STEP_LEAVE, STEP_STORE, STEP_AIM_END } step_ask_t;
step_ask_t steps_button2(steps_t *t);
step_ask_t steps_button3(steps_t *t);
/* What is written over button 1 (when it is free), 2 and 3 */
const char *steps_label(const steps_t *t, int button);
#endif

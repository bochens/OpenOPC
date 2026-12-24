#include "steps.h"
#include <string.h>

void steps_init(steps_t *t)
{
    memset(t, 0, sizeof *t);
    while (t->size < trio_spheres.sizes - 1 && trio_spheres.um[t->size] < 0.99f)
        t->size++;
}

bool steps_done(const steps_t *t, int row)
{
    uint32_t want = row < 3 ? AIM_BIT((unsigned)row, PIN_HEIGHT) | AIM_BIT((unsigned)row, PIN_CENTRE)
                    : row == 3 ? DONE_FLOW : DONE_SPHERES | DONE_CHECKED;
    return (t->guide.done & want) == want;
}

static void to_list(steps_t *t)
{
    t->task = TASK_LIST;
    t->run = RUN_PICK;
    t->cursor = 0;
    while (t->cursor < STEP_ROWS - 1 && steps_done(t, t->cursor))
        t->cursor++;
}

bool steps_heard(steps_t *t, const link_guide_t *g)
{
    bool first = !t->heard;
    t->guide = *g;
    t->heard = true;
    if (!first)
        return false;
    to_list(t);
    if (!g->aim_step || g->aim_step > 3 * PINS)
        return false;
    t->task = TASK_AIM;
    t->laser = (int)(g->aim_step - 1) / PINS;
    t->pin = (int)(g->aim_step - 1) % PINS;
    return true;
}

bool steps_working(const steps_t *t)
{
    return t->guide.state == GUIDE_WORKING || t->run == RUN_ON;
}

bool steps_reading(const steps_t *t)
{
    const link_guide_t *g = &t->guide;
    if (g->state != GUIDE_DONE)
        return false;
    return t->task == TASK_FLOW ? g->job == GUIDE_FLOW
                                : t->task == TASK_AIM && g->job == GUIDE_AIM && (int)g->laser == t->laser && (int)g->pin == t->pin;
}

const char *steps_command(const steps_t *t)
{
    static const char *const aim[3][PINS] = {{"aim green blank", "aim green height", "aim green centre"},
                                             {"aim red blank", "aim red height", "aim red centre"},
                                             {"aim violet blank", "aim violet height", "aim violet centre"}};
    switch (t->task) {
    case TASK_AIM: return aim[t->laser][t->pin];
    case TASK_FLOW: return "flow test";
    case TASK_SPHERES: return "start";
    default: return "forbid"; /* the press had no meaning here */
    }
}

static bool step_done(const steps_t *t)
{
    return t->pin == PIN_BLANK ? t->guide.have_ref >> t->laser & 1 : t->guide.done & AIM_BIT((unsigned)t->laser, (unsigned)t->pin);
}

/* The result can be stored, and it says something new */
static bool can_store(const steps_t *t)
{
    return t->run == RUN_RESULT && !t->stored && t->result.storable && !(t->result.passed && t->guide.done & DONE_SPHERES);
}

step_ask_t steps_button2(steps_t *t)
{
    if (steps_working(t))
        return STEP_NOTHING;
    switch (t->task) {
    case TASK_LIST:
        if (++t->cursor < STEP_ROWS)
            return STEP_NOTHING;
        t->cursor = 0;
        return STEP_LEAVE;
    case TASK_AIM:
        if (t->pin == PIN_BLANK && !step_done(t)) /* the others need it */
            return STEP_NOTHING;
        if (t->pin == PIN_CENTRE && steps_reading(t) && t->guide.passed && t->guide.was_far) {
            t->pin = PIN_HEIGHT; /* once more */
            return STEP_NOTHING;
        }
        if (++t->pin < PINS)
            return STEP_NOTHING;
        t->pin = PIN_BLANK;
        if (++t->laser < 3)
            return STEP_NOTHING;
        t->laser = 0;
        to_list(t);
        return STEP_AIM_END;
    case TASK_FLOW:
        t->task = TASK_SPHERES;
        return STEP_NOTHING;
    default:
        if (can_store(t)) {
            t->stored = true;
            return STEP_STORE;
        }
        t->run = RUN_PICK;
        t->size = (t->size + 1) % trio_spheres.sizes;
        return STEP_NOTHING;
    }
}

step_ask_t steps_button3(steps_t *t)
{
    if (steps_working(t))
        return STEP_NOTHING;
    if (t->task != TASK_LIST) {
        bool aim = t->task == TASK_AIM;
        to_list(t);
        return aim ? STEP_AIM_END : STEP_NOTHING;
    }
    t->run = RUN_PICK;
    t->task = t->cursor < 3 ? TASK_AIM : t->cursor == 3 ? TASK_FLOW : TASK_SPHERES;
    if (t->task == TASK_AIM) {
        t->laser = t->cursor;
        t->pin = PIN_BLANK;
    }
    return STEP_NOTHING;
}

const char *steps_label(const steps_t *t, int button)
{
    bool list = t->task == TASK_LIST;
    if (button == 1)
        return list ? "" : t->task == TASK_AIM ? "Measure" : t->task == TASK_FLOW ? "Test" : "Start";
    if (steps_working(t))
        return "";
    if (button == 3)
        return list ? "Open" : "List";
    switch (t->task) {
    case TASK_LIST: return t->cursor < STEP_ROWS - 1 ? "Next" : "Next page";
    case TASK_AIM: return step_done(t) ? "Next step" : t->pin == PIN_BLANK ? "" : "Skip";
    case TASK_FLOW: return "Next step";
    default: return can_store(t) ? "Store" : "Next size";
    }
}
